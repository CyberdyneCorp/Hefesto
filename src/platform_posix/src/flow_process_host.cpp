// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PosixFlowProcessHost (flow_process_host.hpp).
//
// Owner: RUN.

#include "hefesto/platform_posix/flow_process_host.hpp"

#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <libproc.h>
#include <sys/proc_info.h>
#endif

#include <array>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "hefesto/digital/codes.hpp"

extern char** environ;  // NOLINT(readability-redundant-declaration)

namespace hefesto::platform_posix {

namespace run = digital::run;

namespace {

/// A file descriptor closed by the destructor.
class Fd {
 public:
  explicit Fd(int fd = -1) noexcept : fd_(fd) {}
  Fd(const Fd&) = delete;
  Fd& operator=(const Fd&) = delete;
  ~Fd() {
    if (fd_ >= 0) {
      ::close(fd_);
    }
  }
  [[nodiscard]] int get() const noexcept { return fd_; }

 private:
  int fd_;
};

int open_output(const std::filesystem::path& path) {
  return ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
}

diag::Diagnostic start_error(const run::FlowLaunch& launch, std::string_view what, int error) {
  const std::string program = launch.argv.empty() ? std::string{} : launch.argv.front();
  return diag::make(digital::codes::kInstallUnusable, "Cannot start '" + program + "': " + std::string{what} + ": " +
                                                          std::strerror(error));
}

bool executable(const std::string& path) {
  struct stat st {};
  return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && ::access(path.c_str(), X_OK) == 0;
}

/// argv[0] as given when it holds a '/', else looked up on the launch
/// environment's PATH (not the host's: the login environment decides).
std::optional<std::string> resolve_program(const run::FlowLaunch& launch) {
  const std::string& program = launch.argv.front();
  if (program.find('/') != std::string::npos) {
    return program;
  }
  const auto path = launch.environment.find("PATH");
  std::stringstream dirs{path == launch.environment.end() ? std::string{"/usr/bin:/bin"} : path->second};
  for (std::string dir; std::getline(dirs, dir, ':');) {
    const std::string candidate = (dir.empty() ? std::string{"."} : dir) + "/" + program;
    if (executable(candidate)) {
      return candidate;
    }
  }
  return std::nullopt;
}

class SpawnAttributes {
 public:
  SpawnAttributes() {
    ::posix_spawnattr_init(&attr_);
    short flags = POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
#if defined(POSIX_SPAWN_SETSID)
    flags |= POSIX_SPAWN_SETSID;  // a new session (macOS, glibc >= 2.26)
#else
    flags |= POSIX_SPAWN_SETPGROUP;
    ::posix_spawnattr_setpgroup(&attr_, 0);  // a new process group
#endif
#if defined(POSIX_SPAWN_CLOEXEC_DEFAULT)
    flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;  // only 0, 1 and 2 reach the child
#endif
    ::posix_spawnattr_setflags(&attr_, flags);
    sigset_t none;
    sigemptyset(&none);
    ::posix_spawnattr_setsigmask(&attr_, &none);
    // The host ignores SIGPIPE (PosixProcessRunner); an ignored signal stays
    // ignored across exec, so every catchable signal is reset to default.
    sigset_t all;
    sigemptyset(&all);
    for (int s = 1; s < NSIG; ++s) {
      if (s != SIGKILL && s != SIGSTOP) {
        sigaddset(&all, s);
      }
    }
    ::posix_spawnattr_setsigdefault(&attr_, &all);
  }
  SpawnAttributes(const SpawnAttributes&) = delete;
  SpawnAttributes& operator=(const SpawnAttributes&) = delete;
  ~SpawnAttributes() { ::posix_spawnattr_destroy(&attr_); }
  [[nodiscard]] const posix_spawnattr_t* get() const noexcept { return &attr_; }

 private:
  posix_spawnattr_t attr_{};
};

class SpawnActions {
 public:
  SpawnActions() { ::posix_spawn_file_actions_init(&actions_); }
  SpawnActions(const SpawnActions&) = delete;
  SpawnActions& operator=(const SpawnActions&) = delete;
  ~SpawnActions() { ::posix_spawn_file_actions_destroy(&actions_); }

  void dup_to(int fd, int target) { ::posix_spawn_file_actions_adddup2(&actions_, fd, target); }
  void chdir(const std::string& dir) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    ::posix_spawn_file_actions_addchdir_np(&actions_, dir.c_str());
#pragma GCC diagnostic pop
  }
  [[nodiscard]] const posix_spawn_file_actions_t* get() const noexcept { return &actions_; }

 private:
  posix_spawn_file_actions_t actions_{};
};

std::vector<char*> c_strings(std::vector<std::string>& storage) {
  std::vector<char*> out;
  out.reserve(storage.size() + 1);
  for (std::string& s : storage) {
    out.push_back(s.data());
  }
  out.push_back(nullptr);
  return out;
}

int to_signal(run::Signal signal) noexcept {
  switch (signal) {
    case run::Signal::interrupt:
      return SIGINT;
    case run::Signal::terminate:
      return SIGTERM;
    case run::Signal::kill:
      return SIGKILL;
  }
  return SIGKILL;
}

int exit_code(int status) noexcept {
  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : -1;
}

bool process_exists(long pid) noexcept {
  return pid > 1 && (::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM);
}

/// The recorded group belongs to the recorded process: Hefesto starts the
/// flow as the leader of its own group, so a re-attached record must name a
/// live group leader (process.json is crafted input, Q-DIGITAL-70).
bool leads_recorded_group(const run::ProcessRecord& record) noexcept {
  return record.pgid == record.pid && ::getpgid(static_cast<pid_t>(record.pid)) == static_cast<pid_t>(record.pgid);
}

#if !defined(__APPLE__)
/// Field 22 (starttime) of /proc/<pid>/stat: fields after the command name,
/// which is in parentheses and may hold spaces, start at field 3.
std::optional<std::string> linux_start_time(long pid) {
  std::ifstream in("/proc/" + std::to_string(pid) + "/stat");
  std::string line;
  if (!std::getline(in, line)) {
    return std::nullopt;
  }
  const std::size_t paren = line.rfind(')');
  if (paren == std::string::npos) {
    return std::nullopt;
  }
  std::istringstream fields{line.substr(paren + 1)};
  std::string field;
  for (int index = 3; index <= 22 && (fields >> field); ++index) {
    if (index == 22) {
      return field;
    }
  }
  return std::nullopt;
}
#endif

}  // namespace

PosixFlowProcessHost::PosixFlowProcessHost() = default;

bool PosixFlowProcessHost::elevated() const noexcept {
  return force_elevated_ || ::geteuid() == 0;
}

run::Environment PosixFlowProcessHost::own_environment() const {
  run::Environment env;
  for (char** entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
    const std::string text{*entry};
    const std::size_t equals = text.find('=');
    if (equals != std::string::npos && equals > 0) {
      env.emplace(text.substr(0, equals), text.substr(equals + 1));
    }
  }
  return env;
}

std::optional<std::string> PosixFlowProcessHost::start_time_of(long pid) {
  if (!process_exists(pid)) {
    return std::nullopt;
  }
#if defined(__APPLE__)
  proc_bsdinfo info{};
  if (::proc_pidinfo(static_cast<int>(pid), PROC_PIDTBSDINFO, 0, &info, sizeof info) != static_cast<int>(sizeof info)) {
    return std::nullopt;
  }
  std::array<char, 48> buf{};
  std::snprintf(buf.data(), buf.size(), "%llu.%06llu", static_cast<unsigned long long>(info.pbi_start_tvsec),
                static_cast<unsigned long long>(info.pbi_start_tvusec));
  return std::string{buf.data()};
#else
  return linux_start_time(pid);
#endif
}

diag::Outcome<run::ProcessHandle> PosixFlowProcessHost::start(const run::FlowLaunch& launch) {
  if (elevated()) {
    return diag::make(digital::codes::kRoot, "Hefesto is running as root: it does not start the flow with elevated "
                                             "privileges.");
  }
  if (launch.argv.empty()) {
    return diag::make(digital::codes::kInstallUnusable, "No program to start.");
  }
  const auto program = resolve_program(launch);
  if (!program) {
    return start_error(launch, "not found on the PATH of the launch environment", ENOENT);
  }
  const Fd input{::open("/dev/null", O_RDONLY | O_CLOEXEC)};
  const Fd output{open_output(launch.stdout_path)};
  const Fd error{launch.stderr_path ? open_output(*launch.stderr_path) : -1};
  if (input.get() < 0 || output.get() < 0 || (launch.stderr_path && error.get() < 0)) {
    return start_error(launch, "cannot open its input or output file", errno);
  }
  SpawnActions actions;
  actions.dup_to(input.get(), STDIN_FILENO);
  actions.dup_to(output.get(), STDOUT_FILENO);
  actions.dup_to(launch.stderr_path ? error.get() : output.get(), STDERR_FILENO);
  if (!launch.working_directory.empty()) {
    actions.chdir(launch.working_directory.string());
  }
  const SpawnAttributes attributes;
  std::vector<std::string> args = launch.argv;
  std::vector<std::string> env;
  for (const auto& [name, value] : launch.environment) {
    env.push_back(name + "=" + value);
  }
  std::vector<char*> argv = c_strings(args);
  std::vector<char*> envp = c_strings(env);
  pid_t pid = 0;
  const int rc = ::posix_spawn(&pid, program->c_str(), actions.get(), attributes.get(), argv.data(), envp.data());
  if (rc != 0) {
    return start_error(launch, "posix_spawn failed", rc);
  }
  run::ProcessHandle handle;
  handle.child = true;
  handle.record.pid = pid;
  handle.record.pgid = pid;  // a new session or group led by the child
  handle.record.start_time = start_time_of(pid).value_or("unknown");
  return handle;
}

run::ProcessState PosixFlowProcessHost::poll(const run::ProcessHandle& handle) {
  const long pid = handle.record.pid;
  if (!handle.child) {
    const auto now = start_time_of(pid);
    return run::ProcessState{now && *now == handle.record.start_time, std::nullopt};
  }
  std::lock_guard lock{mutex_};
  if (const auto it = exited_.find(pid); it != exited_.end()) {
    return run::ProcessState{false, it->second};
  }
  int status = 0;
  const pid_t got = ::waitpid(static_cast<pid_t>(pid), &status, WNOHANG);
  if (got == 0) {
    return run::ProcessState{true, std::nullopt};
  }
  if (got < 0) {
    return run::ProcessState{false, std::nullopt};  // not our child any more (reaped elsewhere)
  }
  exited_[pid] = exit_code(status);
  return run::ProcessState{false, exited_[pid]};
}

bool PosixFlowProcessHost::reaped(long pid) {
  std::lock_guard lock{mutex_};
  return exited_.contains(pid);
}

diag::Status PosixFlowProcessHost::signal(const run::ProcessHandle& handle, run::Signal signal) {
  const long pgid = handle.record.pgid;
  if (pgid <= 1 || handle.record.pid <= 1) {
    return diag::make(digital::codes::kRunLimit, "process.json names no process group; nothing was signalled.");
  }
  if (!handle.child && (start_time_of(handle.record.pid) != handle.record.start_time ||
                        !leads_recorded_group(handle.record))) {
    return diag::Done{};  // gone, PID reused, or the record names a group the process does not lead
  }
  if (handle.child && reaped(handle.record.pid) && process_exists(handle.record.pid)) {
    // A group id stays reserved while any member lives; a live process with
    // the reaped child's PID means the old group is empty and the id reused.
    return diag::Done{};
  }
  if (::kill(static_cast<pid_t>(-pgid), to_signal(signal)) != 0 && errno != ESRCH) {
    return diag::make(digital::codes::kInstallUnusable,
                      "Cannot signal process group " + std::to_string(pgid) + ": " + std::strerror(errno));
  }
  return diag::Done{};
}

std::optional<run::ProcessHandle> PosixFlowProcessHost::reattach(const run::ProcessRecord& record) {
  if (record.pid <= 1 || record.pgid <= 1 || record.start_time.empty()) {
    return std::nullopt;
  }
  const auto now = start_time_of(record.pid);
  if (!now || *now != record.start_time) {
    return std::nullopt;  // ended, or the PID was reused (Q-DIGITAL-23)
  }
  if (!leads_recorded_group(record)) {
    return std::nullopt;  // the record pairs the PID with another group (Q-DIGITAL-70)
  }
  return run::ProcessHandle{record, false};
}

}  // namespace hefesto::platform_posix

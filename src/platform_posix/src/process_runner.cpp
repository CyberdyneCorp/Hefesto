// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "hefesto/platform_posix/process_runner.hpp"

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
// Linux packages build against glibc 2.28 (Q-TAPEOUT-140), whose headers lack
// posix_spawn_file_actions_addchdir_np (glibc 2.29). It is declared weak there
// and checked before use, so a host without it reports ENOSYS instead of
// crashing.
#if defined(__GLIBC__)
#if !__GLIBC_PREREQ(2, 29)
extern "C" int posix_spawn_file_actions_addchdir_np(posix_spawn_file_actions_t*, const char*) __attribute__((weak));
#endif
#endif
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "hefesto/diag/codes.hpp"

extern char** environ;  // NOLINT(readability-redundant-declaration)

namespace hefesto::platform_posix {

namespace {

// posix_spawn_file_actions_addchdir_np, or ENOSYS where the C library lacks it.
int add_spawn_chdir(posix_spawn_file_actions_t* actions, const char* dir) {
#if defined(__GLIBC__)
#if !__GLIBC_PREREQ(2, 29)
  if (&::posix_spawn_file_actions_addchdir_np == nullptr) {
    return ENOSYS;
  }
#endif
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
  return ::posix_spawn_file_actions_addchdir_np(actions, dir);
#pragma GCC diagnostic pop
}

using platform::ProcessOutput;
using platform::ProcessRequest;
using platform::ProcessStop;
using Clock = std::chrono::steady_clock;

diag::Diagnostic process_error(const ProcessRequest& request, std::string_view what, int error) {
  return diag::make(diag::codes::kPlatformProcess, "cannot " + std::string{what} + " '" + request.program +
                                                       "': " + std::strerror(error));
}

// Creates a pipe whose ends are close-on-exec, so a child spawned by another
// thread never inherits them (it would hold our write end open and our reader
// would never see EOF). posix_spawn's dup2 onto 0-2 clears the flag there.
bool make_cloexec_pipe(std::array<int, 2>& fds) {
#if defined(__linux__)
  return ::pipe2(fds.data(), O_CLOEXEC) == 0;
#else
  // No pipe2 on macOS: run() holds spawn_mutex() from pipe creation to spawn,
  // so no other run() can spawn between these calls.
  if (::pipe(fds.data()) != 0) {
    return false;
  }
  for (const int fd : fds) {
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
  }
  return true;
#endif
}

std::mutex& spawn_mutex() {
  static std::mutex mutex;
  return mutex;
}

// A close-on-exec pipe whose ends close themselves.
class Pipe {
 public:
  Pipe() {
    if (!make_cloexec_pipe(fds_)) {
      fds_ = {-1, -1};
    }
  }
  Pipe(const Pipe&) = delete;
  Pipe& operator=(const Pipe&) = delete;
  ~Pipe() {
    close_read();
    close_write();
  }

  [[nodiscard]] bool valid() const noexcept { return fds_[0] >= 0; }
  [[nodiscard]] int read_end() const noexcept { return fds_[0]; }
  [[nodiscard]] int write_end() const noexcept { return fds_[1]; }
  void close_read() noexcept { close_fd(fds_[0]); }
  void close_write() noexcept { close_fd(fds_[1]); }

 private:
  static void close_fd(int& fd) noexcept {
    if (fd >= 0) {
      ::close(fd);
      fd = -1;
    }
  }
  std::array<int, 2> fds_{-1, -1};
};

class FileActions {
 public:
  FileActions() { ::posix_spawn_file_actions_init(&actions_); }
  FileActions(const FileActions&) = delete;
  FileActions& operator=(const FileActions&) = delete;
  ~FileActions() { ::posix_spawn_file_actions_destroy(&actions_); }

  void dup_to(int fd, int target) { ::posix_spawn_file_actions_adddup2(&actions_, fd, target); }
  // The _np spelling exists on every supported host (glibc >= 2.29, macOS
  // >= 10.15); macOS 26 deprecates it in favour of a name older hosts lack.
  [[nodiscard]] int chdir(const std::string& dir) { return add_spawn_chdir(&actions_, dir.c_str()); }
  [[nodiscard]] const posix_spawn_file_actions_t* get() const noexcept { return &actions_; }

 private:
  posix_spawn_file_actions_t actions_{};
};

// A request with a time or output limit runs in its own process group, so
// that stopping it also stops whatever it started.
bool limited(const ProcessRequest& request) {
  return request.timeout.count() > 0 || request.max_output_bytes > 0;
}

class SpawnAttributes {
 public:
  explicit SpawnAttributes(bool own_group) {
    ::posix_spawnattr_init(&attributes_);
    if (own_group) {
      ::posix_spawnattr_setflags(&attributes_, POSIX_SPAWN_SETPGROUP);
      ::posix_spawnattr_setpgroup(&attributes_, 0);
    }
  }
  SpawnAttributes(const SpawnAttributes&) = delete;
  SpawnAttributes& operator=(const SpawnAttributes&) = delete;
  ~SpawnAttributes() { ::posix_spawnattr_destroy(&attributes_); }
  [[nodiscard]] const posix_spawnattr_t* get() const noexcept { return &attributes_; }

 private:
  posix_spawnattr_t attributes_{};
};

struct ChildPipes {
  Pipe in;
  Pipe out;
  Pipe err;
  [[nodiscard]] bool valid() const noexcept { return in.valid() && out.valid() && err.valid(); }
};

// Returns 0, or the errno of a working directory the spawn cannot set.
int configure_actions(FileActions& actions, const ChildPipes& pipes, const ProcessRequest& request) {
  actions.dup_to(pipes.in.read_end(), STDIN_FILENO);
  actions.dup_to(pipes.out.write_end(), STDOUT_FILENO);
  actions.dup_to(pipes.err.write_end(), STDERR_FILENO);
  // Every pipe fd is close-on-exec, so the child keeps only 0, 1 and 2.
  if (request.working_directory) {
    return actions.chdir(request.working_directory->string());
  }
  return 0;
}

std::vector<char*> make_argv(const ProcessRequest& request, std::vector<std::string>& storage) {
  storage.clear();
  storage.push_back(request.program);
  storage.insert(storage.end(), request.args.begin(), request.args.end());
  std::vector<char*> argv;
  for (auto& s : storage) {
    argv.push_back(s.data());
  }
  argv.push_back(nullptr);
  return argv;
}

std::vector<char*> make_envp(const ProcessRequest& request, std::vector<std::string>& storage) {
  storage.clear();
  for (const auto& [name, value] : *request.environment) {
    storage.push_back(name + "=" + value);
  }
  std::vector<char*> envp;
  for (auto& s : storage) {
    envp.push_back(s.data());
  }
  envp.push_back(nullptr);
  return envp;
}

// posix_spawnp looks a bare name up on the host's PATH; a request with its
// own environment means that environment's PATH. Only absolute entries are
// used: an empty or relative one would run a file of the working folder,
// which may be the untrusted repository. Empty when nothing is found.
std::string program_file(const ProcessRequest& request) {
  if (!request.environment || request.program.find('/') != std::string::npos) {
    return request.program;
  }
  const auto path = request.environment->find("PATH");
  std::string_view rest = path == request.environment->end() ? std::string_view{} : std::string_view{path->second};
  while (!rest.empty()) {
    const std::size_t end = std::min(rest.find(':'), rest.size());
    const std::string file = std::string{rest.substr(0, end)} + "/" + request.program;
    if (file.front() == '/' && end > 0 && ::access(file.c_str(), X_OK) == 0) {
      return file;
    }
    rest.remove_prefix(std::min(end + 1, rest.size()));
  }
  return {};
}

// Moves data between the parent ends of the pipes until both outputs close.
class Pump {
 public:
  Pump(ChildPipes& pipes, const ProcessRequest& request, std::optional<Clock::time_point> deadline,
       ProcessOutput& output)
      : pipes_(pipes), input_(request.stdin_data), deadline_(deadline), max_(request.max_output_bytes),
        output_(output) {}

  // Returns with output_.stopped set when a limit was reached.
  void run() {
    if (input_.empty()) {
      pipes_.in.close_write();
    }
    while (pipes_.out.read_end() >= 0 || pipes_.err.read_end() >= 0) {
      std::array<pollfd, 3> fds = {pollfd{pipes_.out.read_end(), POLLIN, 0}, pollfd{pipes_.err.read_end(), POLLIN, 0},
                                   pollfd{pipes_.in.write_end(), POLLOUT, 0}};
      const int ready = ::poll(fds.data(), fds.size(), wait_ms());
      if (ready < 0 && errno != EINTR) {
        return;
      }
      if (ready > 0) {
        drain(fds[0], pipes_.out, output_.stdout_data);
        drain(fds[1], pipes_.err, output_.stderr_data);
        feed(fds[2]);
      }
      if (check_limits()) {
        return;
      }
    }
  }

 private:
  // The poll timeout: until the deadline (rounded up), or without end.
  [[nodiscard]] int wait_ms() const {
    if (!deadline_) {
      return -1;
    }
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(*deadline_ - Clock::now()).count();
    return static_cast<int>(std::clamp<std::int64_t>(left, 0, INT_MAX));
  }

  bool check_limits() {
    if (max_ > 0 && output_.stdout_data.size() + output_.stderr_data.size() > max_) {
      output_.stopped = ProcessStop::output_limit;
    } else if (deadline_ && Clock::now() >= *deadline_) {
      output_.stopped = ProcessStop::timeout;
    }
    return output_.stopped != ProcessStop::none;
  }

  static void drain(const pollfd& fd, Pipe& pipe, std::string& sink) {
    if (fd.fd < 0 || (fd.revents & (POLLIN | POLLHUP | POLLERR)) == 0) {
      return;
    }
    std::array<char, 4096> buffer{};
    const ssize_t n = ::read(fd.fd, buffer.data(), buffer.size());
    if (n > 0) {
      sink.append(buffer.data(), static_cast<std::size_t>(n));
    } else if (n == 0 || errno != EINTR) {
      pipe.close_read();
    }
  }

  void feed(const pollfd& fd) {
    if (fd.fd < 0 || fd.revents == 0) {
      return;
    }
    const ssize_t n = (fd.revents & POLLOUT) != 0 ? ::write(fd.fd, input_.data(), input_.size()) : -1;
    if (n > 0) {
      input_.remove_prefix(static_cast<std::size_t>(n));
    }
    if (n <= 0 || input_.empty()) {
      pipes_.in.close_write();
    }
  }

  ChildPipes& pipes_;
  std::string_view input_;
  std::optional<Clock::time_point> deadline_;
  std::uint64_t max_;
  ProcessOutput& output_;
};

int wait_for(pid_t pid) {
  int status = 0;
  while (::waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) {
      return -1;
    }
  }
  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : -1;
}

// 1 once the child has exited (it stays a zombie, so its pid and process
// group id are not reused), 0 while it runs, -1 when it cannot be waited for.
int child_exited(pid_t pid) {
  siginfo_t info{};
  if (::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOHANG | WNOWAIT) != 0) {
    return errno == EINTR ? 0 : -1;
  }
  return info.si_pid == pid ? 1 : 0;
}

// The end of a limited run: a child that closed its output but still runs
// has until the deadline; then what is left of its group is killed.
int finish_group(pid_t pid, std::optional<Clock::time_point> deadline, ProcessOutput& output) {
  while (output.stopped == ProcessStop::none && child_exited(pid) == 0) {
    if (deadline && Clock::now() >= *deadline) {
      output.stopped = ProcessStop::timeout;
    } else {
      std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
  }
  (void)::kill(-pid, SIGKILL);
  return wait_for(pid);
}

}  // namespace

PosixProcessRunner::PosixProcessRunner() {
  std::signal(SIGPIPE, SIG_IGN);
}

diag::Outcome<ProcessOutput> PosixProcessRunner::run(const ProcessRequest& request) {
  std::vector<std::string> storage;
  std::vector<char*> argv = make_argv(request, storage);
  std::vector<std::string> env_storage;
  std::vector<char*> envp = request.environment ? make_envp(request, env_storage) : std::vector<char*>{};
  const std::string program = program_file(request);
  if (program.empty()) {
    return process_error(request, "start", ENOENT);
  }
  const SpawnAttributes attributes{limited(request)};
  std::unique_lock spawn_lock{spawn_mutex()};
  ChildPipes pipes;
  if (!pipes.valid()) {
    return process_error(request, "create pipes for", errno);
  }
  FileActions actions;
  if (const int chdir_error = configure_actions(actions, pipes, request); chdir_error != 0) {
    return process_error(request, "set the working directory of", chdir_error);
  }

  pid_t pid = 0;
  const std::optional<Clock::time_point> deadline =
      request.timeout.count() > 0 ? std::optional{Clock::now() + request.timeout} : std::nullopt;
  const int rc = ::posix_spawnp(&pid, program.c_str(), actions.get(), attributes.get(), argv.data(),
                                request.environment ? envp.data() : environ);
  spawn_lock.unlock();
  if (rc != 0) {
    return process_error(request, "start", rc);
  }
  pipes.in.close_read();
  pipes.out.close_write();
  pipes.err.close_write();

  ProcessOutput output;
  Pump{pipes, request, deadline, output}.run();
  output.exit_code = limited(request) ? finish_group(pid, deadline, output) : wait_for(pid);
  return output;
}

}  // namespace hefesto::platform_posix

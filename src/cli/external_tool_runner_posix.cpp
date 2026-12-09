// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The POSIX ExternalToolRunner (see external_tool_runner_posix.hpp; design
// D8, Q-TAPEOUT-61).
//
// Owner: HOSTS (m13-tapeout-signoff).

#include "external_tool_runner_posix.hpp"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"

extern char** environ;  // NOLINT(readability-redundant-declaration)

namespace hefesto::cli {

namespace {

namespace so = tapeout::signoff;
using Clock = std::chrono::steady_clock;

constexpr auto kPoll = std::chrono::milliseconds{20};

// The environment of the child: ours, with the additions replacing names.
std::vector<std::string> environment_of(const so::ToolRequest& request) {
  std::vector<std::string> env;
  for (char** e = environ; e != nullptr && *e != nullptr; ++e) {
    const std::string entry{*e};
    const std::string name = entry.substr(0, entry.find('='));
    const bool replaced = std::any_of(request.environment.begin(), request.environment.end(),
                                      [&name](const auto& add) { return add.first == name; });
    if (!replaced) {
      env.push_back(entry);
    }
  }
  for (const auto& [name, value] : request.environment) {
    env.push_back(name + "=" + value);
  }
  return env;
}

std::vector<char*> pointers(std::vector<std::string>& words) {
  std::vector<char*> out;
  out.reserve(words.size() + 1);
  for (auto& w : words) {
    out.push_back(w.data());
  }
  out.push_back(nullptr);
  return out;
}

int open_log(const platform::Path& path) {
  const std::string name = path.empty() ? std::string{"/dev/null"} : path.string();
  return ::open(name.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
}

// The last kToolLogTail bytes of `path`.
std::string tail_of(const platform::Path& path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) {
    return {};
  }
  const auto size = static_cast<std::size_t>(in.tellg());
  const std::size_t keep = std::min(size, so::kToolLogTail);
  in.seekg(static_cast<std::streamoff>(size - keep));
  std::string text(keep, '\0');
  in.read(text.data(), static_cast<std::streamsize>(keep));
  return text;
}

int exit_code_of(int status) {
  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : -1;
}

// 1 when the leader has exited, 0 while it runs, -1 when it cannot be
// waited for (ECHILD: reaped elsewhere, e.g. under SIGCHLD = SIG_IGN).
// WNOWAIT leaves it a zombie, so its pid and process group id stay reserved
// until reap() sends the group SIGKILL.
int leader_exited(pid_t pid) {
  siginfo_t info{};
  if (::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOHANG | WNOWAIT) != 0) {
    return errno == EINTR ? 0 : -1;
  }
  return info.si_pid == pid ? 1 : 0;
}

// SIGTERM to the group, then up to `grace` for the leader to exit.
void stop_group(pid_t pid, std::chrono::milliseconds grace) {
  (void)::kill(-pid, SIGTERM);
  const auto deadline = Clock::now() + grace;
  while (Clock::now() < deadline && leader_exited(pid) == 0) {
    std::this_thread::sleep_for(kPoll);
  }
}

// SIGKILL to what is left of the group (no child of the tool outlives it),
// sent while the leader is not yet reaped; then the leader's status.
int reap(pid_t pid) {
  (void)::kill(-pid, SIGKILL);
  int status = 0;
  while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {
  }
  return status;
}

struct Spawned {
  pid_t pid = -1;
  int error = 0;
};

Spawned spawn(const so::ToolRequest& request, int out, int err) {
  posix_spawn_file_actions_t actions;
  posix_spawnattr_t attr;
  posix_spawn_file_actions_init(&actions);
  posix_spawnattr_init(&attr);
  posix_spawn_file_actions_adddup2(&actions, out, STDOUT_FILENO);
  posix_spawn_file_actions_adddup2(&actions, err, STDERR_FILENO);
  if (!request.working_directory.empty()) {
    posix_spawn_file_actions_addchdir_np(&actions, request.working_directory.c_str());
  }
  posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
  posix_spawnattr_setpgroup(&attr, 0);
  std::vector<std::string> argv_words{request.program};
  argv_words.insert(argv_words.end(), request.args.begin(), request.args.end());
  std::vector<std::string> env_words = environment_of(request);
  auto argv = pointers(argv_words);
  auto envp = pointers(env_words);
  Spawned s;
  s.error = posix_spawnp(&s.pid, request.program.c_str(), &actions, &attr, argv.data(), envp.data());
  posix_spawn_file_actions_destroy(&actions);
  posix_spawnattr_destroy(&attr);
  return s;
}

}  // namespace

diag::Outcome<so::ToolOutcome> PosixExternalToolRunner::run(const so::ToolRequest& request,
                                                            const std::atomic<bool>& cancel,
                                                            std::chrono::seconds timeout) {
  const int out = open_log(request.stdout_path);
  const int err = open_log(request.stderr_path);
  if (out < 0 || err < 0) {
    for (const int fd : {out, err}) {
      if (fd >= 0) {
        ::close(fd);
      }
    }
    return diag::make("TAPEOUT-SIGNOFF-314", "cannot open the log files of " + request.program);
  }
  const Spawned s = spawn(request, out, err);
  ::close(out);
  ::close(err);
  if (s.error != 0) {
    return diag::make("TAPEOUT-SIGNOFF-314", "cannot start " + request.program + ": " + std::strerror(s.error));
  }
  so::ToolOutcome outcome;
  const auto deadline = Clock::now() + timeout;
  for (int exited = leader_exited(s.pid); exited == 0; exited = leader_exited(s.pid)) {
    outcome.cancelled = cancel.load();
    outcome.timed_out = !outcome.cancelled && Clock::now() >= deadline;
    if (outcome.cancelled || outcome.timed_out) {
      stop_group(s.pid, grace_);
      break;
    }
    std::this_thread::sleep_for(kPoll);
  }
  if (leader_exited(s.pid) < 0) {
    const int error = errno;
    (void)::kill(-s.pid, SIGKILL);
    return diag::make("TAPEOUT-SIGNOFF-314", "cannot wait for " + request.program + ": " + std::strerror(error));
  }
  const int status = reap(s.pid);
  outcome.exit_code = exit_code_of(status);
  outcome.stdout_tail = tail_of(request.stdout_path);
  outcome.stderr_tail = tail_of(request.stderr_path);
  return outcome;
}

}  // namespace hefesto::cli

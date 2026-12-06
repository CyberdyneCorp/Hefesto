// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Forked-child harness for the crash handler (openspec/changes/
// m13-operations tasks.md 5.2, 5.6). The child points HOME (and
// XDG_STATE_HOME) at a scratch folder, installs the crash handler, runs a
// hefesto-cli session in-process with --interactive on a standard input
// that never ends, and a helper thread crashes the process once the
// session's crash backup file exists, so the crash happens while a modified
// cell is open. The parent waits for the child and returns what it left.
// POSIX only; test-only.
//
// Owner: CRASH.

#pragma once

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

#include "app.hpp"
#include "hefesto/platform_ops/crash_handler.hpp"
#include "hefesto/version.hpp"

namespace hefesto::ops::test {

enum class CrashHow { null_dereference, abort, uncaught_exception };

struct ChildResult {
  bool signalled = false;
  int signal = 0;
  std::filesystem::path raw_file;     // <root>/pending/<id>.raw
  std::filesystem::path backup_dir;   // the session's crash backup folder
  std::filesystem::path root;
};

inline std::string read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

inline std::filesystem::path scratch_root(std::string_view name) {
  const auto root = std::filesystem::temp_directory_path() /
                    ("hefesto-ops-" + std::string{name} + "-" + std::to_string(::getpid()));
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  return root;
}

inline std::filesystem::path backup_dir_for(const std::filesystem::path& root) {
#if defined(__APPLE__)
  return root / "Library" / "Application Support" / "Hefesto" / "CrashBackups";
#else
  return root / "xdg" / "hefesto" / "crash-backups";
#endif
}

inline bool has_backup(const std::filesystem::path& dir) {
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
    if (entry.path().extension() == ".backup" && entry.file_size(ec) > 0) {
      return true;
    }
  }
  return false;
}

[[noreturn]] inline void crash_now(CrashHow how) {
  switch (how) {
    case CrashHow::null_dereference: {
      volatile int* volatile pointer = nullptr;
      *pointer = 42;  // NOLINT(clang-analyzer-core.NullDereference): the crash under test
      break;
    }
    case CrashHow::abort:
      std::abort();
    case CrashHow::uncaught_exception:
      throw std::runtime_error("uncaught on purpose");
  }
  std::abort();
}

[[noreturn]] inline void child_main(const std::filesystem::path& root, const std::string& id, CrashHow how,
                                    const std::vector<std::string>& script) {
  for (const int sig : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP}) {
    std::signal(sig, SIG_DFL);  // drop the test runner's handlers
  }
  ::setenv("HOME", root.c_str(), 1);
  ::setenv("XDG_STATE_HOME", (root / "xdg").c_str(), 1);
  ::setenv("HEFESTO_STATE_DIR", (root / "state").c_str(), 1);
  int fds[2] = {-1, -1};
  if (::pipe(fds) != 0 || ::dup2(fds[0], STDIN_FILENO) < 0) {
    std::_Exit(90);
  }
  platform_ops::install_crash_handler(ProcessKind::cli,
                                      CrashConfig{root / "pending", id, std::string{hefesto::version()}});
  const std::filesystem::path backups = backup_dir_for(root);
  std::thread trigger([backups, how] {
    for (int i = 0; i < 600 && !has_backup(backups); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    crash_now(how);
  });
  std::vector<std::string_view> args;
  for (const auto& word : script) {
    args.emplace_back(word);
  }
  std::FILE* sink = std::tmpfile();
  (void)hefesto::cli::run(args, sink, sink);
  trigger.join();  // not reached: the trigger crashes the process
  std::_Exit(91);
}

/// Forks, runs child_main in the child and waits (at most 60 s).
inline ChildResult run_crashing_child(std::string_view name, CrashHow how, const std::vector<std::string>& script) {
  ChildResult result;
  result.root = scratch_root(name);
  const std::string id = "abcdef0123456789abcdef0123456789";
  result.raw_file = result.root / "pending" / (id + ".raw");
  result.backup_dir = backup_dir_for(result.root);
  std::fflush(nullptr);  // the child must not repeat the runner's buffered output
  const pid_t pid = ::fork();
  if (pid == 0) {
    child_main(result.root, id, how, script);
  }
  int status = 0;
  for (int i = 0; i < 1200; ++i) {
    if (::waitpid(pid, &status, WNOHANG) == pid) {
      result.signalled = WIFSIGNALED(status);
      result.signal = result.signalled ? WTERMSIG(status) : 0;
      return result;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  ::kill(pid, SIGKILL);
  (void)::waitpid(pid, &status, 0);
  return result;
}

/// The script of a session that opens a modified cell and saves its crash backup.
inline std::vector<std::string> backup_script(const std::string& cell, const std::string& label,
                                              const std::filesystem::path& project) {
  return {"--no-log", "--interactive", "--project", project.string(), "-c",
          "load " + cell + "; box 0 0 10 10; label " + label + "; getcell " + label + "_missing; crash save"};
}

}  // namespace hefesto::ops::test

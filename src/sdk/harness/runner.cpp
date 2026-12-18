// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-cli sessions of the harness. Owner: HARNESS.

#include "runner.hpp"

#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string_view>
#include <system_error>
#include <thread>

#include "app.hpp"
#include "tcl_scripts.hpp"

namespace hefesto::plugin_test {
namespace {

namespace fs = std::filesystem;

std::string read_text(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

void write_text(const fs::path& path, const std::string& text) {
  std::ofstream out(path, std::ios::binary);
  out << text;
}

// Ends the process when a session outlives its timeout: a hung plugin call
// cannot be interrupted from outside, and CTest's own timeout says less.
class Watchdog {
 public:
  Watchdog(std::uint32_t seconds, std::string label) : label_(std::move(label)) {
    thread_ = std::thread([this, seconds] {
      std::unique_lock lock(mutex_);
      if (!done_cv_.wait_for(lock, std::chrono::seconds(seconds), [this] { return done_; })) {
        std::fprintf(stderr, "hefesto-plugin-test: %s did not finish within %u s\n", label_.c_str(), seconds);
        std::fflush(stderr);
        std::_Exit(kExitHang);
      }
    });
  }
  ~Watchdog() {
    {
      std::lock_guard lock(mutex_);
      done_ = true;
    }
    done_cv_.notify_all();
    thread_.join();
  }
  Watchdog(const Watchdog&) = delete;
  Watchdog& operator=(const Watchdog&) = delete;

 private:
  std::string label_;
  std::mutex mutex_;
  std::condition_variable done_cv_;
  bool done_ = false;
  std::thread thread_;
};

// The working directory for the lifetime of the object.
class InFolder {
 public:
  explicit InFolder(const fs::path& folder) : previous_(fs::current_path()) { fs::current_path(folder); }
  ~InFolder() {
    std::error_code ec;
    fs::current_path(previous_, ec);
  }
  InFolder(const InFolder&) = delete;
  InFolder& operator=(const InFolder&) = delete;

 private:
  fs::path previous_;
};

struct Streams {
  std::FILE* out = nullptr;
  std::FILE* err = nullptr;
  ~Streams() {
    if (out != nullptr) {
      std::fclose(out);
    }
    if (err != nullptr) {
      std::fclose(err);
    }
  }
};

void copy_folder(const fs::path& source, const fs::path& target) {
  for (const auto& entry : fs::directory_iterator(source)) {
    const auto name = entry.path().filename();
    if (name == kHarnessDir) {
      continue;
    }
    fs::copy(entry.path(), target / name, fs::copy_options::recursive | fs::copy_options::copy_symlinks);
  }
}

}  // namespace

std::vector<std::string> session_arguments(const Options& options, const PluginUnderTest& plugin,
                                           const SessionPlan& plan) {
  std::vector<std::string> args{"--no-log", "--diagnostics=json"};
  const auto loading = plugin_arguments(plugin, options.yes_permissions ? &*options.yes_permissions : nullptr);
  args.insert(args.end(), loading.begin(), loading.end());
  if (options.tech) {
    std::error_code ec;
    args.insert(args.end(), {"-T", fs::absolute(*options.tech, ec).string()});
  }
  args.insert(args.end(), plan.extra_args.begin(), plan.extra_args.end());
  args.insert(args.end(), plan.scripts.begin(), plan.scripts.end());
  return args;
}

SessionOutcome run_session(const Options& options, const PluginUnderTest& plugin, const SessionPlan& plan) {
  const auto args = session_arguments(options, plugin, plan);
  const std::vector<std::string_view> views(args.begin(), args.end());
  Streams streams;
  streams.out = std::fopen((plan.work / kConsoleFile).c_str(), "wb");
  streams.err = std::fopen(plan.capture_diagnostics ? (plan.work / kDiagnosticsFile).c_str() : "/dev/null", "wb");
  if (streams.out == nullptr || streams.err == nullptr) {
    return {kExitFailed, 0.0};
  }
  std::setvbuf(streams.err, nullptr, _IONBF, 0);  // the prelude measures the file between commands
  const auto start = std::chrono::steady_clock::now();
  int status = kExitFailed;
  {
    const InFolder in_work{plan.work};
    const Watchdog watchdog{plan.timeout, plan.label};
    status = cli::run(views, streams.out, streams.err);
  }
  const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
  return {status, elapsed.count()};
}

fs::path make_work_folder(const Options& options, const fs::path& source_dir, const std::string& stem,
                          std::size_t index) {
  std::error_code ec;
  const fs::path base = options.work_dir ? fs::absolute(*options.work_dir, ec) : fs::temp_directory_path(ec);
  const fs::path work = base / (stem + "-" + std::to_string(::getpid()) + "-" + std::to_string(index));
  fs::remove_all(work, ec);
  fs::create_directories(work / kHarnessDir);
  if (!source_dir.empty()) {
    copy_folder(source_dir, work);
  }
  const fs::path canonical = fs::weakly_canonical(work, ec);
  write_text(canonical / kPreludeFile, prelude_script(canonical.string()));
  write_text(canonical / kEpilogueFile, epilogue_script());
  return canonical;
}

FileResult run_test_file(const Options& options, const PluginUnderTest& plugin, const fs::path& test,
                         std::size_t index) {
  FileResult result;
  result.file = test;
  std::error_code ec;
  if (!fs::is_regular_file(test, ec)) {
    result.failures.push_back({test.string(), "no such test file"});
    return result;
  }
  const fs::path source = fs::absolute(test, ec);
  result.work = make_work_folder(options, source.parent_path(), test.stem().string(), index);
  write_text(result.work / kRunFile, run_script(source.filename().string()));
  SessionPlan plan{result.work, {kPreludeFile, kRunFile, kEpilogueFile}, {}, true,
                   options.timeout, test.string()};
  const SessionOutcome outcome = run_session(options, plugin, plan);
  result.exit_status = outcome.exit_status;
  result.seconds = outcome.seconds;
  const std::string diagnostics = read_text(result.work / kDiagnosticsFile);
  judge_records(read_text(result.work / kResultsFile), result.work, diagnostics, result);
  if (!result.completed) {
    result.failures.push_back({test.filename().string(), "the test file stopped before its end (hefesto-cli exit status " +
                                                             std::to_string(outcome.exit_status) + ")"});
  }
  result.console = read_text(result.work / kConsoleFile) + diagnostics;
  if (result.passed() && !options.keep) {
    fs::remove_all(result.work, ec);
  }
  return result;
}

PrivateStateDir::PrivateStateDir() {
  if (const char* previous = std::getenv("HEFESTO_STATE_DIR"); previous != nullptr) {  // NOLINT(concurrency-mt-unsafe)
    previous_ = previous;
  }
  std::error_code ec;
  path_ = fs::temp_directory_path(ec) / ("hefesto-plugin-test-state-" + std::to_string(::getpid()));
  fs::remove_all(path_, ec);
  fs::create_directories(path_, ec);
  ::setenv("HEFESTO_STATE_DIR", path_.c_str(), 1);  // NOLINT(concurrency-mt-unsafe): before any session runs
}

PrivateStateDir::~PrivateStateDir() {
  if (previous_) {
    ::setenv("HEFESTO_STATE_DIR", previous_->c_str(), 1);  // NOLINT(concurrency-mt-unsafe)
  } else {
    ::unsetenv("HEFESTO_STATE_DIR");  // NOLINT(concurrency-mt-unsafe)
  }
  std::error_code ec;
  fs::remove_all(path_, ec);
}

}  // namespace hefesto::plugin_test

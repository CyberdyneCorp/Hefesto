// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Crash breadcrumbs in hefesto-cli (capability plugin-api, Requirements
// "Fault handling", "Fault counter and breadcrumbs"; Q-PLUGIN-21; m13-plugins
// task 12.4): the mapped breadcrumb file, and "Crash attribution"
// (PLUGIN-FLT-01) with a child hefesto-cli that dereferences NULL inside the
// crash fixture, then a second run that names the plugin.
// Owner: FAULT.

#include <catch2/catch_test_macros.hpp>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "hefesto/plugin/fault/breadcrumb.hpp"
#include "plugin_breadcrumb_posix.hpp"

namespace fs = std::filesystem;
namespace fault = hefesto::plugin::fault;

namespace {

#define FAULT_TAGS "[cap:plugin-api][req:Fault handling]"
#define COUNTER_TAGS "[cap:plugin-api][req:Fault counter and breadcrumbs]"

/// A fresh directory under the system temp folder, removed afterwards.
struct TempDir {
  TempDir() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    path = fs::temp_directory_path() / ("hefesto-crumb-" + std::to_string(::getpid()) + "-" + std::to_string(stamp));
    fs::create_directories(path);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
  fs::path path;
};

std::string read_file(const fs::path& path) {
  std::ifstream in(path);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

}  // namespace

TEST_CASE("The breadcrumb file keeps an open record after the store is gone", COUNTER_TAGS) {
  TempDir dir;
  const fs::path file = dir.path / "plugins" / "breadcrumb";
  {
    auto opened = hefesto::cli::PosixBreadcrumbStore::open(file);
    REQUIRE(opened.store != nullptr);
    auto& store = opened.store;
    fault::Breadcrumb crumb{store->bytes()};
    crumb.start_session();
    (void)crumb.open("org.example.viafix", "1.2.0", fault::CallbackKind::command);
  }  // unmapped with the record open, as a crash leaves it
  CHECK(fs::file_size(file) == hefesto::plugin::kBreadcrumbBytes);
  auto copy = hefesto::cli::PosixBreadcrumbStore::read(file);
  REQUIRE(copy != nullptr);
  const auto record = fault::Breadcrumb::read_open(copy->bytes());
  REQUIRE(record.has_value());
  CHECK(record->id == "org.example.viafix");
  CHECK_FALSE(hefesto::cli::PosixBreadcrumbStore::read(dir.path / "missing").operator bool());
  const auto below = hefesto::cli::PosixBreadcrumbStore::open(file / "below-a-file");
  CHECK(below.store == nullptr);
  CHECK_FALSE(below.busy);
  CHECK_FALSE(below.error.empty());
}

// Regression (review of PR #198): every session mapped the same file without
// a lock; a second session read the first one's open record as a crash
// (PLUGIN-FAULT-002), then wiped it, and both wrote the same slots.
TEST_CASE("Two sessions at once: only the first writes the breadcrumb file", COUNTER_TAGS) {
  TempDir dir;
  const fs::path file = dir.path / "plugins" / "breadcrumb";
  auto first = hefesto::cli::PosixBreadcrumbStore::open(file);
  REQUIRE(first.store != nullptr);
  fault::Breadcrumb crumb{first.store->bytes()};
  crumb.start_session();
  (void)crumb.open("org.example.viafix", "1.2.0", fault::CallbackKind::command);  // inside a callback now
  const auto second = hefesto::cli::PosixBreadcrumbStore::open(file);
  CHECK(second.store == nullptr);
  CHECK(second.busy);
  CHECK(hefesto::cli::PosixBreadcrumbStore::read(file) == nullptr);  // --no-plugins reports nothing either
  REQUIRE(fault::Breadcrumb::read_open(first.store->bytes()).has_value());  // the first session's record is intact
  first.store.reset();  // the session ends (or crashes): the lock goes with it
  const auto later = hefesto::cli::PosixBreadcrumbStore::open(file);
  REQUIRE(later.store != nullptr);
  CHECK_FALSE(later.busy);
}

#if defined(HEFESTO_CLI_EXE) && defined(HEFESTO_CRASH_FIXTURE_ROOT)

namespace {

struct Child {
  int status = 0;
  std::string output;
};

/// Runs hefesto-cli with HEFESTO_STATE_DIR, HOME and XDG_DATA_HOME in
/// `state` (no installed plugin is found) and, with `fixture`, the crash
/// fixture's root, collecting stdout and stderr.
Child run_cli(const fs::path& state, const std::string& extra, bool fixture = true) {
  const fs::path out = state / "out.txt";
  const std::string root = fixture ? std::string{"--developer-mode --plugin-path '"} + HEFESTO_CRASH_FIXTURE_ROOT + "' " : "";
  const std::string command = "HEFESTO_STATE_DIR='" + state.string() + "' HOME='" + state.string() +
                              "' XDG_DATA_HOME='" + (state / "data").string() + "' '" + HEFESTO_CLI_EXE +
                              "' --no-log " + root + extra + " > '" + out.string() + "' 2>&1";
  Child child;
  child.status = std::system(command.c_str());  // NOLINT(cert-env33-c,concurrency-mt-unsafe): the test's own child
  child.output = read_file(out);
  return child;
}

}  // namespace

TEST_CASE("Crash attribution (PLUGIN-FLT-01)", FAULT_TAGS) {
  TempDir state;
  const Child sane = run_cli(state.path, "--plugin org.example.crash -c 'puts [nullcrash::ok]'");
  REQUIRE(sane.status == 0);
  CHECK(sane.output.find("PLUGIN-FAULT-002") == std::string::npos);

  const Child crashed = run_cli(state.path, "--plugin org.example.crash -c 'nullcrash::null; puts survived'");
  CHECK(crashed.status != 0);
  CHECK(crashed.output.find("survived") == std::string::npos);

  // --no-plugins reads the record without clearing it.
  const Child reported = run_cli(state.path, "--no-plugins -c 'puts next'");
  CHECK(reported.status == 0);
  CHECK(reported.output.find("PLUGIN-FAULT-002") != std::string::npos);

  // The next session names the plugin and how to start without it, and still loads it.
  const Child next = run_cli(state.path, "--plugin org.example.crash -c 'puts [nullcrash::ok]'");
  CHECK(next.status == 0);
  INFO(next.output);
  CHECK(next.output.find("PLUGIN-FAULT-002") != std::string::npos);
  CHECK(next.output.find("the previous session ended during a call into org.example.crash 1.0.0 (command callback)") !=
        std::string::npos);
  CHECK(next.output.find("--safe-mode") != std::string::npos);
  CHECK(next.output.find("\n1\n") != std::string::npos);

  // A session that ended cleanly leaves nothing to report.
  const Child after = run_cli(state.path, "-c 'puts again'");
  CHECK(after.output.find("PLUGIN-FAULT-002") == std::string::npos);
}

// Regression (CI of PR #198, golden UI-G-081): every session kept the
// locked breadcrumb file open from startup, so `*files` listed a descriptor
// Magic does not have. A session holds it only once a native plugin loads.
TEST_CASE("A session without native plugins holds no breadcrumb descriptor", COUNTER_TAGS) {
  TempDir state;
  const Child plain = run_cli(state.path, "-c '*files'", false);
  REQUIRE(plain.status == 0);
  const fs::path file = state.path / "plugins" / "breadcrumb";
  struct stat info {};
  REQUIRE(::stat(file.c_str(), &info) == 0);  // created when the previous session was checked
  const std::string inode = "inode number " + std::to_string(info.st_ino) + ")";
  INFO(plain.output);
  CHECK(plain.output.find("file descriptor 0: open") != std::string::npos);
  CHECK(plain.output.find(inode) == std::string::npos);

  // A session with a native plugin holds the file (locked) until it ends; *files lists it.
  const Child loaded = run_cli(state.path, "--plugin org.example.crash -c 'puts [nullcrash::ok]; *files'");
  REQUIRE(loaded.status == 0);
  INFO(loaded.output);
  CHECK(loaded.output.find(inode) != std::string::npos);
}

#endif

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The environment, time and output limits of the POSIX process runner
// (capability hefesto-collaboration-and-diff "Diff and merge input limits",
// the two git limits; openspec/changes/m10-diff-collab task 6.1, design D9).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <thread>

#include "hefesto/platform_posix/process_runner.hpp"

namespace fs = std::filesystem;
namespace platform = hefesto::platform;
using platform::ProcessRequest;
using platform::ProcessStop;
using Clock = std::chrono::steady_clock;

#define LIMIT_TAGS "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits]"
#define PLATFORM_TAGS "[cap:hefesto-architecture][req:Platform services abstraction]"

namespace {

ProcessRequest shell(const std::string& script) {
  return ProcessRequest{"/bin/sh", {"-c", script}, std::nullopt, {}};
}

platform::ProcessOutput run(const ProcessRequest& request) {
  hefesto::platform_posix::PosixProcessRunner runner;
  auto out = runner.run(request);
  REQUIRE(out.ok());
  return out.value();
}

struct TempDir {
  TempDir() : path(fs::temp_directory_path() / ("hefesto-run-" + std::to_string(std::random_device{}()))) {
    fs::create_directories(path);
  }
  ~TempDir() {
    std::error_code ignored;
    fs::remove_all(path, ignored);
  }
  fs::path path;
};

}  // namespace

TEST_CASE("a process past its time limit is killed with what it started", LIMIT_TAGS) {
  const TempDir dir;
  const std::string late = (dir.path / "late").string();
  auto request = shell("(sleep 1; : > '" + late + "') & echo started; wait");
  request.timeout = std::chrono::milliseconds{200};
  const auto start = Clock::now();
  const auto out = run(request);
  CHECK(out.stopped == ProcessStop::timeout);
  CHECK(out.stdout_data == "started\n");
  CHECK(Clock::now() - start < std::chrono::seconds{1});
  std::this_thread::sleep_for(std::chrono::milliseconds{1300});
  CHECK_FALSE(fs::exists(late));  // the background child is gone too
}

TEST_CASE("closing its output does not take a process out of its time limit", LIMIT_TAGS) {
  auto request = shell("exec >&- 2>&-; sleep 20");
  request.timeout = std::chrono::milliseconds{200};
  const auto start = Clock::now();
  CHECK(run(request).stopped == ProcessStop::timeout);
  CHECK(Clock::now() - start < std::chrono::seconds{5});
}

TEST_CASE("a process past its output limit is killed", LIMIT_TAGS) {
  for (const char* script : {"while :; do echo xxxxxxxxxxxxxxxx; done", "while :; do echo xxxxxxxxxxxxxxxx >&2; done"}) {
    auto request = shell(script);
    request.max_output_bytes = 100000;
    const auto out = run(request);
    CHECK(out.stopped == ProcessStop::output_limit);
    CHECK(out.stdout_data.size() + out.stderr_data.size() < 100000 + 2 * 4096 + 1);
  }
  auto fits = shell("printf 12345");
  fits.max_output_bytes = 5;
  fits.timeout = std::chrono::seconds{30};
  const auto out = run(fits);
  CHECK(out.stopped == ProcessStop::none);
  CHECK(out.stdout_data == "12345");
  CHECK(out.exit_code == 0);
}

TEST_CASE("a request's environment replaces the host's and finds the program", PLATFORM_TAGS) {
  auto request = shell("echo \"$A:${HOME-unset}\"");
  request.environment = std::map<std::string, std::string>{{"A", "1"}};
  CHECK(run(request).stdout_data == "1:unset\n");

  const TempDir dir;
  {
    std::ofstream(dir.path / "tool") << "#!/bin/sh\necho found\n";
  }
  fs::permissions(dir.path / "tool", fs::perms::owner_all);
  hefesto::platform_posix::PosixProcessRunner runner;
  ProcessRequest named{"tool", {}, dir.path, {}};
  named.environment = std::map<std::string, std::string>{{"PATH", "/nonexistent:" + dir.path.string()}};
  CHECK(run(named).stdout_data == "found\n");
  // Empty and relative entries would run a file of the working folder.
  for (const char* path : {"", ":", ".", "/nonexistent::."}) {
    INFO(path);
    named.environment = std::map<std::string, std::string>{{"PATH", path}};
    CHECK_FALSE(runner.run(named).ok());
  }
  named.environment = std::map<std::string, std::string>{};
  CHECK_FALSE(runner.run(named).ok());
}

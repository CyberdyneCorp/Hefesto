// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 security review (openspec/changes/m9-lvs-simulation task 18.1, design
// D22 "Setup files"): hostile netgen setup files against the X-3 script
// sandbox (hefesto-security "Script sandbox enforcement"). Each attempt must
// fail with a setup error line (the evaluation goes on, as a failing setup
// line does) and leave no trace outside the sandbox, and nothing may block:
// commands that wait on events or standard input must return or stop at the
// budget. The setup texts are Hefesto-authored.
//
// Owner: SECURITY (M9 R10, BETA-EXIT workstream; outside both LVS teams).

#include <catch2/catch_test_macros.hpp>

#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#include "hefesto/lvs/setup/codes.hpp"
#include "hefesto/lvs/setup/setup.hpp"
#include "setup_fixture.hpp"

namespace {

namespace lvs = hefesto::lvs;
namespace fs = std::filesystem;
using setup_test::Pair;

// Creates and returns a directory under `base` that did not exist before:
// <stem>-<pid>-<n> for the first n whose create_directory call makes it.
// create_directory is atomic, so two processes (ctest -j runs the ON and OFF
// cases side by side) or two objects never share one, and neither removes
// the other's directory when it is destroyed.
fs::path claim_fresh_directory(const fs::path& base, const std::string& stem) {
  const std::string prefix = stem + "-" + std::to_string(::getpid()) + "-";
  for (unsigned n = 0;; ++n) {
    fs::path candidate = base / (prefix + std::to_string(n));
    if (fs::create_directory(candidate)) {
      return candidate;
    }
  }
}

// A fresh directory outside every sandbox root, removed afterwards.
class Outside {
 public:
  explicit Outside(std::string_view tag, const fs::path& base = fs::temp_directory_path())
      : path_(claim_fresh_directory(base, "hefesto-sec-" + std::string{tag})) {}
  Outside(const Outside&) = delete;
  Outside& operator=(const Outside&) = delete;
  ~Outside() {
    std::error_code ignored;
    fs::remove_all(path_, ignored);
  }
  [[nodiscard]] const fs::path& path() const noexcept { return path_; }

 private:
  fs::path path_;
};

std::size_t errors_for(std::string_view text, bool compat) {
  Pair pair;
  const auto state = pair.run(text, compat);
  REQUIRE(state.ok());
  return state.value().errors;
}

// Evaluates `text` with a short wall-time budget; returns the elapsed time.
// The evaluation must end (completed, or stopped by the budget).
std::chrono::milliseconds bounded(std::string_view text, bool compat) {
  Pair pair;
  auto ctx = pair.context(compat);
  ctx.time_budget = std::chrono::milliseconds{500};
  const auto start = std::chrono::steady_clock::now();
  const auto state = lvs::evaluate_setup(lvs::Source{"hostile.tcl", std::string{text}}, ctx);
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
  if (!state.ok()) {
    CHECK(state.error().code == lvs::setup_codes::kStepBudget);
  }
  return elapsed;
}

void hostile_commands_fail(bool compat) {
  const Outside outside{"setup"};
  const std::string dir = outside.path().string();
  std::ofstream{outside.path() / "keep.txt"} << "kept\n";
  // One failing line each: process creation, the network, files outside the
  // roots (read, write, create, delete), native code, a child interpreter,
  // and reading another script.
  const std::string text = "exec /bin/sh -c true\n"
                           "socket 127.0.0.1 22\n"
                           "socket -server accept 0\n"
                           "open /etc/passwd\n"
                           "open {" + dir + "/written.txt} w\n"
                           "file mkdir {" + dir + "/made}\n"
                           "file delete -force {" + dir + "}\n"
                           "load /usr/lib/libz.dylib\n"
                           "interp create child\n"
                           "source /etc/passwd\n"
                           "cd /\n";
  CHECK(errors_for(text, compat) == 11);
  CHECK(fs::exists(outside.path() / "keep.txt"));
  CHECK_FALSE(fs::exists(outside.path() / "written.txt"));
  CHECK_FALSE(fs::exists(outside.path() / "made"));
}

// A granted root holding a link to a directory outside it. Deletes reached
// through the link, through `..` and (on macOS) through the /var ->
// /private/var link of the temporary folder must not remove anything outside
// the root.
void deletes_through_links_fail(bool compat) {
  const Outside root{"root"};
  const Outside outside{"target"};
  fs::create_directory(outside.path() / "sub");
  std::ofstream{outside.path() / "keep.txt"} << "kept\n";
  fs::create_directory_symlink(outside.path(), root.path() / "out");
  const std::string in = root.path().string();
  const std::string text = "file delete -force {" + in + "/out/keep.txt}\n"
                           "file delete -force {" + in + "/out/sub}\n"
                           "file delete -force {" + in + "/out/}\n"
                           "file delete -force {" + in + "/../" + outside.path().filename().string() + "}\n";
  Pair pair;
  auto ctx = pair.context(compat);
  ctx.sandbox.granted_roots.push_back(root.path());
  const auto state = lvs::evaluate_setup(lvs::Source{"hostile.tcl", text}, ctx);
  REQUIRE(state.ok());
  CHECK(state.value().errors == 4);
  CHECK(fs::exists(outside.path() / "keep.txt"));
  CHECK(fs::is_directory(outside.path() / "sub"));
}

void nothing_blocks(bool compat) {
  // An endless loop, an endless recursion, waiting on a variable nobody sets,
  // a long sleep and reading standard input all return or hit the budget.
  for (const std::string_view text : {"while {1} {}\n", "proc r {} { r }\nr\n", "vwait ::never\n", "after 600000\n",
                                      "gets stdin\n", "update\n"}) {
    INFO(text);
    CHECK(bounded(text, compat) < std::chrono::seconds{5});
  }
}

}  // namespace

TEST_CASE("Hostile setup file: exec, socket, files outside the roots, load, interp and source fail (netgen-compat ON)",
          "[cap:lvs-setup-file][req:Setup file language and runtime]") {
  hostile_commands_fail(true);
}

TEST_CASE("Hostile setup file: exec, socket, files outside the roots, load, interp and source fail (netgen-compat OFF)",
          "[cap:lvs-setup-file][req:Setup file language and runtime]") {
  hostile_commands_fail(false);
}

TEST_CASE("Hostile setup file: file delete through a link or .. out of a granted root fails (netgen-compat ON)",
          "[cap:lvs-setup-file][req:Setup file language and runtime]") {
  deletes_through_links_fail(true);
}

TEST_CASE("Hostile setup file: file delete through a link or .. out of a granted root fails (netgen-compat OFF)",
          "[cap:lvs-setup-file][req:Setup file language and runtime]") {
  deletes_through_links_fail(false);
}

TEST_CASE("Hostile setup file test directories: a name another run holds is never reused",
          "[cap:lvs-setup-file][req:Setup file language and runtime]") {
  // Regression (CI run 52322855773): the name came from steady_clock alone
  // and create_directories accepted a directory that already existed, so two
  // runs (the ON and OFF cases side by side under ctest -j) could share one
  // and the first to finish removed the other's. A taken name is skipped.
  const fs::path base = fs::temp_directory_path();
  const fs::path taken = base / ("hefesto-sec-claim-" + std::to_string(::getpid()) + "-0");
  fs::create_directories(taken);
  std::ofstream{taken / "keep.txt"} << "kept\n";
  {
    const Outside outside{"claim", base};
    CHECK(outside.path() != taken);
    CHECK(fs::is_empty(outside.path()));
  }
  CHECK(fs::exists(taken / "keep.txt"));
  std::error_code ignored;
  fs::remove_all(taken, ignored);
}

TEST_CASE("Hostile setup file: loops, recursion, event waits and stdin reads end (netgen-compat ON)",
          "[cap:lvs-setup-file][req:Setup evaluation is bounded and cancellable]") {
  nothing_blocks(true);
}

TEST_CASE("Hostile setup file: loops, recursion, event waits and stdin reads end (netgen-compat OFF)",
          "[cap:lvs-setup-file][req:Setup evaluation is bounded and cancellable]") {
  nothing_blocks(false);
}

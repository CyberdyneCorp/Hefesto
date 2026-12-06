// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The crash handler in forked children (capability
// hefesto-product-operations "Crash report storage and preview", "Opt-in
// crash reporting"; openspec/changes/m13-operations tasks.md 5.2; design
// D6, Q-TAPEOUT-129): for a null dereference, abort() and an uncaught
// exception, the raw record exists and validates, the child still dies
// with the original signal (the previous handler ran), and the session's
// crash backup of the modified cell is on disk. Linux and macOS.
//
// Owner: CRASH.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <csignal>
#include <filesystem>
#include <span>
#include <string>

#include "hefesto/ops/crash/raw_record.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "hefesto/ops/crash/store.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform_ops/crash_handler.hpp"
#include "hefesto/platform_ops/symbolizer.hpp"
#include "support/crash_child.hpp"

namespace crash = hefesto::ops::crash;
namespace optest = hefesto::ops::test;

#define STORE_TAGS "[cap:hefesto-product-operations][req:Crash report storage and preview]"

namespace {

crash::RawRecord checked_record(const optest::ChildResult& child) {
  REQUIRE(std::filesystem::exists(child.raw_file));
  const std::string bytes = optest::read_file(child.raw_file);
  const auto record = crash::validate_raw(std::as_bytes(std::span{bytes.data(), bytes.size()}));
  REQUIRE(record.ok());
  CHECK(record.value().body.header.process == 1);  // hefesto-cli
  CHECK(record.value().body.header.frame_count > 0);
  CHECK(record.value().body.header.module_count > 0);
  CHECK(record.value().body.header.code_count > 0);  // the session's diagnostics reached the ring
  CHECK(optest::has_backup(child.backup_dir));       // the cell crash backup still ran
  return record.value();
}

void run_case(optest::CrashHow how, std::string_view name, crash::CrashKind kind, std::initializer_list<int> signals) {
  const auto root = optest::scratch_root(std::string{name} + "-project");
  const auto child = optest::run_crashing_child(name, how, optest::backup_script("top", "a", root));
  REQUIRE(child.signalled);
  CHECK(std::find(signals.begin(), signals.end(), child.signal) != signals.end());
  const auto record = checked_record(child);
  CHECK(record.body.header.kind == static_cast<std::int32_t>(kind));
  std::filesystem::remove_all(child.root);
  std::filesystem::remove_all(root);
}

}  // namespace

TEST_CASE("a null dereference leaves a valid raw record and dies with SIGSEGV", STORE_TAGS) {
  // Apple silicon reports a null-page write as SIGSEGV; some kernels as SIGBUS.
  run_case(optest::CrashHow::null_dereference, "segv", crash::CrashKind::segv, {SIGSEGV});
}

TEST_CASE("abort() leaves a valid raw record and dies with SIGABRT", STORE_TAGS) {
  run_case(optest::CrashHow::abort, "abort", crash::CrashKind::abrt, {SIGABRT});
}

TEST_CASE("an uncaught exception leaves a valid raw record and dies with SIGABRT", STORE_TAGS) {
  run_case(optest::CrashHow::uncaught_exception, "exception", crash::CrashKind::exception, {SIGABRT});
}

TEST_CASE("the next launch turns the raw record into a report with Hefesto symbols only", STORE_TAGS) {
  const auto root = optest::scratch_root("symbols-project");
  const auto child = optest::run_crashing_child("symbols", optest::CrashHow::null_dereference,
                                                optest::backup_script("top", "a", root));
  REQUIRE(child.signalled);
  hefesto::platform::LocalFileSystem fs;
  crash::Store store{fs, child.root};
  const auto symbolizer = hefesto::platform_ops::make_dladdr_symbolizer();
  auto build = crash::this_build();
  const auto diagnostics = store.process_pending(build, *symbolizer, "");
  CHECK(diagnostics.empty());
  const auto reports = store.list();
  REQUIRE(reports.ok());
  REQUIRE(reports.value().size() == 1);
  CHECK(reports.value().front().process == "hefesto-cli");
  CHECK(reports.value().front().signal == "SIGSEGV");
  CHECK_FALSE(std::filesystem::exists(child.raw_file));
  std::filesystem::remove_all(child.root);
  std::filesystem::remove_all(root);
}

TEST_CASE("installing the handler twice is ignored and a clean exit deletes the empty record", STORE_TAGS) {
  const auto root = optest::scratch_root("clean");
  std::fflush(nullptr);
  const pid_t pid = ::fork();
  if (pid == 0) {
    const std::string id = "00112233445566778899aabbccddeeff";
    hefesto::platform_ops::install_crash_handler(hefesto::ops::ProcessKind::cli,
                                                 hefesto::ops::CrashConfig{root / "pending", id, "x"});
    hefesto::platform_ops::install_crash_handler(hefesto::ops::ProcessKind::desktop,
                                                 hefesto::ops::CrashConfig{root / "other", "", "x"});
    const bool open = std::filesystem::exists(root / "pending" / (id + ".raw")) &&
                      !std::filesystem::exists(root / "other") &&
                      hefesto::platform_ops::current_report_id() == id;
    hefesto::platform_ops::uninstall_crash_handler();
    const bool gone = !std::filesystem::exists(root / "pending" / (id + ".raw"));
    std::_Exit(open && gone ? 0 : 1);
  }
  int status = 0;
  REQUIRE(::waitpid(pid, &status, 0) == pid);
  CHECK(WIFEXITED(status));
  CHECK(WEXITSTATUS(status) == 0);
  std::filesystem::remove_all(root);
}

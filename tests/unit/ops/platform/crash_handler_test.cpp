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
#include <array>
#include <utility>
#include <cstring>
#include <chrono>
#include <fstream>
#include <csignal>
#include <filesystem>
#include <span>
#include <string>

#include "hefesto/ops/crash/raw_record.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "hefesto/ops/crash/store.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/ops/ports.hpp"
#include "hefesto/platform_ops/crash_handler.hpp"
#include "hefesto/platform_ops/symbolizer.hpp"
#include "support/crash_child.hpp"

#include <dlfcn.h>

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

// Regression (review of PR #189, finding 11): the module table was taken
// once at install, so a module loaded later (the Vulkan ICD, the GPU
// driver) was missing from the record. refresh_crash_modules() re-reads it.
TEST_CASE("a module loaded after install is in the record once the modules are refreshed", STORE_TAGS) {
  // The first system library that is not loaded yet but can be.
#if defined(__APPLE__)
  const std::array<std::pair<const char*, std::string_view>, 4> candidates = {{
      {"/usr/lib/libpcap.A.dylib", "libpcap"},
      {"/usr/lib/libexslt.dylib", "libexslt"},
      {"/usr/lib/libedit.3.dylib", "libedit"},
      {"/usr/lib/libsqlite3.dylib", "libsqlite3"}}};
#else
  const std::array<std::pair<const char*, std::string_view>, 4> candidates = {{
      {"libz.so.1", "libz.so"}, {"libbz2.so.1.0", "libbz2.so"}, {"liblzma.so.5", "liblzma.so"},
      {"libexpat.so.1", "libexpat.so"}}};
#endif
  const char* library = nullptr;
  std::string_view stem;
  for (const auto& [path, name] : candidates) {
    if (::dlopen(path, RTLD_NOW | RTLD_NOLOAD) == nullptr) {
      library = path;
      stem = name;
      break;
    }
  }
  if (library == nullptr) {
    WARN("every candidate library is already loaded in the test process: nothing to check");
    return;
  }
  const auto root = optest::scratch_root("late-module");
  const std::string id = "0f1e2d3c4b5a69788796a5b4c3d2e1f0";
  std::fflush(nullptr);
  const pid_t pid = ::fork();
  if (pid == 0) {
    std::signal(SIGSEGV, SIG_DFL);  // the handler chains to the default action, not to Catch2's reporter
    hefesto::platform_ops::install_crash_handler(hefesto::ops::ProcessKind::cli,
                                                 hefesto::ops::CrashConfig{root / "pending", id, "x"});
    hefesto::ops::set_module_refresh(&hefesto::platform_ops::refresh_modules);
    if (::dlopen(library, RTLD_NOW) == nullptr) {
      std::_Exit(3);
    }
    hefesto::ops::refresh_crash_modules();
    ::raise(SIGSEGV);
    std::_Exit(4);
  }
  int status = 0;
  REQUIRE(::waitpid(pid, &status, 0) == pid);
  if (WIFEXITED(status) && WEXITSTATUS(status) == 3) {
    WARN(library << " cannot be loaded here: nothing to check");
    std::filesystem::remove_all(root);
    return;
  }
  REQUIRE(WIFSIGNALED(status));
  const std::string bytes = optest::read_file(root / "pending" / (id + ".raw"));
  const auto record = crash::validate_raw(std::as_bytes(std::span{bytes.data(), bytes.size()}));
  REQUIRE(record.ok());
  bool found = false;
  for (std::uint32_t i = 0; i < record.value().body.header.module_count; ++i) {
    found = found || std::string_view{record.value().body.modules[i].name.data()}.starts_with(stem);
  }
  CHECK(found);
  std::filesystem::remove_all(root);
}

// Regression (review of PR #189, finding 3): the handler locks its record,
// so another launch's Store keeps it however old its mtime is.
TEST_CASE("a running process's record stays locked and is kept by the store when a day old", STORE_TAGS) {
  const auto root = optest::scratch_root("held");
  std::fflush(nullptr);
  const pid_t pid = ::fork();
  if (pid == 0) {
    const std::string id = "ffeeddccbbaa99887766554433221100";
    const auto raw = root / "pending" / (id + ".raw");
    hefesto::platform_ops::install_crash_handler(hefesto::ops::ProcessKind::cli,
                                                 hefesto::ops::CrashConfig{root / "pending", id, "x"});
    std::filesystem::last_write_time(raw, std::filesystem::file_time_type::clock::now() - std::chrono::hours{48});
    hefesto::platform::LocalFileSystem fs;
    crash::Store store{fs, root};
    store.set_in_use([](const hefesto::platform::Path& path) { return hefesto::platform_ops::record_in_use(path); });
    const crash::NullSymbolizer none;
    const bool clean = store.process_pending(crash::BuildInfo{}, none, "").empty();
    const bool kept = std::filesystem::exists(raw) && hefesto::platform_ops::record_in_use(raw);
    hefesto::platform_ops::uninstall_crash_handler();
    std::_Exit(clean && kept ? 0 : 1);
  }
  int status = 0;
  REQUIRE(::waitpid(pid, &status, 0) == pid);
  CHECK(WIFEXITED(status));
  CHECK(WEXITSTATUS(status) == 0);
  // An unlocked file (its owner gone) is not in use.
  std::filesystem::create_directories(root / "pending");
  const auto orphan = root / "pending" / "orphan.raw";
  std::ofstream{orphan};
  CHECK_FALSE(hefesto::platform_ops::record_in_use(orphan));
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

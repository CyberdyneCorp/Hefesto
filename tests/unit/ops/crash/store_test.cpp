// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The crash report store (capability hefesto-product-operations "Crash
// report storage and preview", "Operations input limits";
// openspec/changes/m13-operations tasks.md 5.4; Q-TAPEOUT-130, -153), on an
// in-memory file system with an injected clock. Native: the same in both
// magic-compat modes.
//
// Owner: CRASH.

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "hefesto/ops/crash/codes.hpp"
#include "hefesto/ops/crash/raw_record.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "hefesto/ops/crash/store.hpp"
#include "hefesto/platform/file_system.hpp"

#include <unistd.h>

namespace crash = hefesto::ops::crash;
namespace platform = hefesto::platform;

#define STORE_TAGS "[cap:hefesto-product-operations][req:Crash report storage and preview]"
#define LIMIT_TAGS "[cap:hefesto-product-operations][req:Operations input limits]"

namespace {

const platform::Path kDir{"/state/CrashReports"};

std::string id_of(int n) {
  char buffer[40] = {};
  std::snprintf(buffer, sizeof buffer, "%032x", n);
  return buffer;
}

std::string report_at(int day) {
  char buffer[200] = {};
  std::snprintf(buffer, sizeof buffer,
                R"({"format":"hefesto-crash/1","time":"2026-11-%02dT10:00:00Z","process":"hefesto","signal":"SIGSEGV"})",
                day);
  return buffer;
}

std::chrono::system_clock::time_point day_point(int y, int m, int d) {
  using namespace std::chrono;
  return sys_days{year{y} / month{static_cast<unsigned>(m)} / day{static_cast<unsigned>(d)}};
}

std::string raw_bytes(const crash::RawRecord& record) {
  std::string out(sizeof record, '\0');
  std::memcpy(out.data(), &record, sizeof record);
  return out;
}

}  // namespace

TEST_CASE("Pending reports are capped", STORE_TAGS) {
  // GIVEN 20 pending reports
  platform::MemoryFileSystem fs;
  crash::Store store{fs, kDir};
  for (int i = 1; i <= 20; ++i) {
    CHECK(store.add(id_of(i), report_at(i)).empty());
  }
  REQUIRE(store.list().value().size() == 20);
  // WHEN another crash is recorded
  const auto diagnostics = store.add(id_of(21), report_at(21));
  // THEN the oldest report is deleted, and 20 reports remain
  REQUIRE(diagnostics.size() == 1);
  CHECK(diagnostics.front().code == crash::codes::kPendingCapped);
  const auto reports = store.list().value();
  REQUIRE(reports.size() == crash::kPendingCap);
  CHECK(reports.front().id == id_of(2));
  CHECK(reports.back().id == id_of(21));
  CHECK_FALSE(store.show(id_of(1)).ok());
}

TEST_CASE("show returns the exact stored bytes; delete and delete all remove them", STORE_TAGS) {
  platform::MemoryFileSystem fs;
  crash::Store store{fs, kDir};
  REQUIRE(store.add(id_of(1), report_at(1)).empty());
  REQUIRE(store.add(id_of(2), report_at(2)).empty());
  CHECK(store.show(id_of(1)).value() == report_at(1));
  const auto summary = store.list().value().front();
  CHECK(summary == crash::ReportSummary{id_of(1), "2026-11-01T10:00:00Z", "hefesto", "SIGSEGV"});
  REQUIRE(store.remove(id_of(1)).ok());
  CHECK(store.show(id_of(1)).error().code == crash::codes::kNoSuchReport);
  CHECK(store.remove(id_of(1)).error().code == crash::codes::kNoSuchReport);
  CHECK(store.remove("../../etc/passwd").error().code == crash::codes::kNoSuchReport);
  REQUIRE(store.remove_all().ok());
  CHECK(store.list().value().empty());
}

// Regression (review of PR #189, finding 2): a wrong-typed member of a stored
// report threw nlohmann::type_error out of `crashreport list`.
TEST_CASE("a stored report with wrong-typed members lists with empty fields", STORE_TAGS) {
  platform::MemoryFileSystem fs;
  crash::Store store{fs, kDir};
  REQUIRE(store.add(id_of(1), R"({"format":"hefesto-crash/1","time":7,"process":["x"],"signal":null})").empty());
  const auto reports = store.list();
  REQUIRE(reports.ok());
  REQUIRE(reports.value().size() == 1);
  CHECK(reports.value().front() == crash::ReportSummary{id_of(1), "", "", ""});
}

TEST_CASE("a sent report is deleted and only its id is kept for 90 days", STORE_TAGS) {
  platform::MemoryFileSystem fs;
  crash::Store store{fs, kDir};
  REQUIRE(store.add(id_of(1), report_at(1)).empty());
  REQUIRE(store.mark_sent(id_of(1), day_point(2026, 1, 1)).ok());
  CHECK(store.list().value().empty());
  CHECK(store.sent_ids() == std::vector<std::string>{id_of(1)});
  CHECK(fs.read(kDir / "sent.log").value() == id_of(1) + " 2026-01-01\n");
  // 90 days later it is still there; 91 days later it is pruned.
  CHECK(store.prune(day_point(2026, 4, 1)).empty());
  CHECK(store.sent_ids().size() == 1);
  CHECK(store.prune(day_point(2026, 4, 2)).empty());
  CHECK(store.sent_ids().empty());
}

TEST_CASE("sent.log is capped at 1 MiB, keeping its newest lines", LIMIT_TAGS) {
  platform::MemoryFileSystem fs;
  crash::Store store{fs, kDir};
  std::string log;
  for (int i = 0; log.size() <= crash::kSentLogLimit + 100; ++i) {
    log += id_of(i) + " 2026-03-01\n";
  }
  REQUIRE(fs.write_atomic(kDir / "sent.log", log + "garbage line\n").ok());
  const auto diagnostics = store.prune(day_point(2026, 3, 2));
  REQUIRE(diagnostics.size() == 1);
  CHECK(diagnostics.front().code == crash::codes::kSentLogTruncated);
  CHECK(diagnostics.front().text.find("1 MiB") != std::string::npos);
  const std::string kept = fs.read(kDir / "sent.log").value();
  CHECK(kept.size() <= crash::kSentLogLimit);
  CHECK(log.ends_with(kept));
}

TEST_CASE("the next launch builds reports from raw records", STORE_TAGS) {
  platform::MemoryFileSystem fs;
  crash::Store store{fs, kDir};
  const platform::Path pending = kDir / "pending";
  REQUIRE(fs.write_atomic(pending / (id_of(1) + ".raw"), raw_bytes(crash::synthetic_record())).ok());
  REQUIRE(fs.write_atomic(pending / (id_of(2) + ".raw"), "short").ok());
  REQUIRE(fs.write_atomic(pending / (id_of(3) + ".raw"), "").ok());                 // a running process
  REQUIRE(fs.write_atomic(pending / (id_of(4) + ".raw"), raw_bytes(crash::synthetic_record())).ok());  // own
  const crash::NullSymbolizer none;
  const auto diagnostics = store.process_pending(crash::BuildInfo{}, none, id_of(4));
  REQUIRE(diagnostics.size() == 1);
  CHECK(diagnostics.front().code == crash::codes::kRawSize);
  CHECK(store.show(id_of(1)).ok());
  CHECK_FALSE(fs.exists(pending / (id_of(1) + ".raw")));
  CHECK_FALSE(fs.exists(pending / (id_of(2) + ".raw")));
  CHECK(fs.exists(pending / (id_of(3) + ".raw")));
  CHECK(fs.exists(pending / (id_of(4) + ".raw")));
  const crash::NullSymbolizer symbolizer;
  CHECK(store.show(id_of(1)).value() == crash::build_report(crash::synthetic_record(), {}, symbolizer, id_of(1)).value());
}

// Regression (review of PR #189, finding 3): the empty record of a session
// open for more than a day was deleted by any other launch, so its crash
// later went to an unlinked file.
TEST_CASE("an old empty record a live process holds is kept; an unheld one is removed", STORE_TAGS) {
  const auto root = std::filesystem::temp_directory_path() / ("hefesto-ops-store-held-" + std::to_string(::getpid()));
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root / "pending");
  const auto held = root / "pending" / (id_of(1) + ".raw");
  const auto dead = root / "pending" / (id_of(2) + ".raw");
  for (const auto& path : {held, dead}) {
    std::ofstream{path};
    std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now() - std::chrono::hours{48});
  }
  platform::LocalFileSystem fs;
  crash::Store store{fs, root};
  store.set_in_use([&](const platform::Path& path) { return path == held; });
  const crash::NullSymbolizer none;
  CHECK(store.process_pending(crash::BuildInfo{}, none, "").empty());
  CHECK(std::filesystem::exists(held));
  CHECK_FALSE(std::filesystem::exists(dead));
  std::filesystem::remove_all(root);
}

TEST_CASE("report ids are 32 lower-case hexadecimal digits", STORE_TAGS) {
  CHECK(crash::is_report_id(id_of(7)));
  CHECK_FALSE(crash::is_report_id("0123456789ABCDEF0123456789abcdef"));
  CHECK_FALSE(crash::is_report_id("0123"));
  CHECK_FALSE(crash::is_report_id("../x"));
}

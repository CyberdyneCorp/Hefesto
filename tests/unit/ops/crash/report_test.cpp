// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The hefesto-crash/1 builder (capability hefesto-product-operations
// "Crash report storage and preview", "Opt-in crash reporting";
// openspec/changes/m13-operations tasks.md 5.3; Q-TAPEOUT-128, -132).
// Native: the same report with magic-compat ON and OFF.
//
// Owner: CRASH.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <optional>
#include <span>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "hefesto/diag/codes.hpp"
#include "hefesto/ops/crash/codes.hpp"
#include "hefesto/ops/crash/raw_record.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "support/json_schema.hpp"

namespace crash = hefesto::ops::crash;

#define STORE_TAGS "[cap:hefesto-product-operations][req:Crash report storage and preview]"
#define CRASH_TAGS "[cap:hefesto-product-operations][req:Opt-in crash reporting]"

namespace {

constexpr std::string_view kId = "0123456789abcdef0123456789abcdef";

/// Names every frame it is asked about, so the builder's own rule decides.
class EveryFrameSymbolizer final : public crash::Symbolizer {
 public:
  std::optional<std::string> symbol(std::string_view module, std::uint64_t offset) const override {
    return std::string{module} + "+" + std::to_string(offset);
  }
};

crash::BuildInfo build_info(std::string version = "0.0.0-example") {
  crash::BuildInfo b;
  b.app_version = std::move(version);
  b.commit = "abc123";
  b.build_type = "Release";
  b.os_name = "macOS";
  b.os_version = "14.5";
  b.arch = "arm64";
  b.gpu_device = "Apple M3 Pro";
  b.gpu_driver = "MoltenVK 1.2.11";
  return b;
}

nlohmann::json schema() {
  std::ifstream in(std::string{HEFESTO_SOURCE_DIR} + "/assets/ops/schemas/crash-report-1.json");
  REQUIRE(in);
  std::stringstream text;
  text << in.rdbuf();
  return nlohmann::json::parse(text.str());
}

nlohmann::json report_of(const crash::RawRecord& record, const crash::Symbolizer& symbolizer,
                         const crash::BuildInfo& build = build_info()) {
  const auto text = crash::build_report(record, build, symbolizer, kId);
  REQUIRE(text.ok());
  return nlohmann::json::parse(text.value());
}

}  // namespace

TEST_CASE("a crash report conforms to assets/ops/schemas/crash-report-1.json", STORE_TAGS) {
  const EveryFrameSymbolizer symbolizer;
  const auto report = report_of(crash::synthetic_record(), symbolizer);
  const auto errors = hefesto::ops::test::schema_errors(report, schema());
  for (const auto& e : errors) {
    UNSCOPED_INFO(e);
  }
  CHECK(errors.empty());
  CHECK(report["format"] == "hefesto-crash/1");
  CHECK(report["id"] == kId);
  CHECK(report["time"] == "2025-12-06T00:00:00Z");
  CHECK(report["process"] == "hefesto");
  CHECK(report["signal"] == "SIGSEGV");
  CHECK(report["app"]["commit"] == "abc123");
  CHECK(report["gpu"]["driver"] == "MoltenVK 1.2.11");
}

// Regression (review of PR #189, finding 4): a crash of 0.0.0-example
// reported after an update named the reporting build's version and commit.
TEST_CASE("a report names the crashed build's version, not the reporting build's", STORE_TAGS) {
  const EveryFrameSymbolizer symbolizer;
  const auto report = report_of(crash::synthetic_record(), symbolizer, build_info("9.9.9"));
  CHECK(report["app"]["version"] == "0.0.0-example");
  CHECK(report["app"]["commit"] == "");
  CHECK(report["app"]["build_type"] == "");
  CHECK(hefesto::ops::test::schema_errors(report, schema()).empty());
  const auto same = report_of(crash::synthetic_record(), symbolizer);
  CHECK(same["app"]["version"] == "0.0.0-example");
  CHECK(same["app"]["build_type"] == "Release");
}

TEST_CASE("a system frame carries its module basename and offset, never a symbol", STORE_TAGS) {
  const EveryFrameSymbolizer symbolizer;
  const auto report = report_of(crash::synthetic_record(), symbolizer);
  REQUIRE(report["frames"].size() == 2);
  CHECK(report["frames"][0]["module"] == "libsystem_c.dylib");
  CHECK(report["frames"][0]["offset"] == "0x1234");
  CHECK(report["frames"][0]["symbol"] == "");
  CHECK(report["frames"][1]["module"] == "hefesto");
  CHECK(report["frames"][1]["offset"] == "0x45678");
  CHECK(report["frames"][1]["symbol"] == "hefesto+284280");
}

TEST_CASE("frames of another build are not symbolized", STORE_TAGS) {
  const EveryFrameSymbolizer symbolizer;
  const auto report = report_of(crash::synthetic_record(), symbolizer, build_info("9.9.9"));
  CHECK(report["frames"][1]["symbol"] == "");
}

TEST_CASE("a module path is reduced to a sanitized basename", STORE_TAGS) {
  auto record = crash::synthetic_record();
  std::snprintf(record.body.modules[1].name.data(), record.body.modules[1].name.size(), "/Users/x/lib odd$.so");
  const crash::NullSymbolizer none;
  const auto report = report_of(record, none);
  CHECK(report["frames"][0]["module"] == "lib_odd_.so");
}

// Regression (fuzz_ops_crash_raw): the crashed build's version is free text
// in the record and was copied verbatim, so a record with "/.0.1" as its
// version put a '/' (a path fragment) in the report.
TEST_CASE("the crashed build's version is sanitized like a basename", STORE_TAGS) {
  auto record = crash::empty_record();
  record.body.header.kind = static_cast<std::int32_t>(crash::CrashKind::segv);
  std::snprintf(record.body.header.app_version.data(), record.body.header.app_version.size(), "/.0.1");
  const auto checked = crash::validate_raw(std::as_bytes(std::span{&record, 1}));
  REQUIRE(checked.ok());
  const crash::NullSymbolizer none;
  const auto text = crash::build_report(checked.value(), build_info(), none, kId);
  REQUIRE(text.ok());
  CHECK(std::count(text.value().begin(), text.value().end(), '/') == 1);  // only "hefesto-crash/1"
  CHECK(text.value().find('\n') == std::string::npos);
  const auto report = nlohmann::json::parse(text.value());
  CHECK(report["app"]["version"] == "_.0.1");
  CHECK(report["app"]["commit"] == "");
  // A version with a newline, a quote and a path stays one token.
  std::snprintf(record.body.header.app_version.data(), record.body.header.app_version.size(), "1.0\n\"/usr/lib\"");
  CHECK(report_of(record, none)["app"]["version"] == "1.0___usr_lib_");
}

TEST_CASE("codes are reported without their messages", STORE_TAGS) {
  const crash::NullSymbolizer none;
  const auto report = report_of(crash::synthetic_record(), none);
  REQUIRE(report["codes"].size() == 2);
  CHECK(report["codes"][0] == nlohmann::json{{"code", "CMD-USAGE-001"}, {"severity", "error"}});
  CHECK(report["codes"][1] == nlohmann::json{{"code", "CLI-LOG-001"}, {"severity", "warning"}});
  // A record written by a build with another code table names no code.
  auto record = crash::synthetic_record();
  record.body.header.code_table_size += 1;
  const auto other = report_of(record, none);
  CHECK(other["codes"][0]["code"] == "unknown");
}

TEST_CASE("an uncaught exception and an address outside every module are reported", CRASH_TAGS) {
  auto record = crash::synthetic_record();
  record.body.header.kind = static_cast<std::int32_t>(crash::CrashKind::exception);
  record.body.frames[0] = 0x10;
  const crash::NullSymbolizer none;
  const auto report = report_of(record, none);
  CHECK(report["signal"] == "uncaught-exception");
  CHECK(report["frames"][0]["module"] == "unknown");
}

TEST_CASE("the report is the same bytes each time", STORE_TAGS) {
  const crash::NullSymbolizer none;
  const auto a = crash::build_report(crash::synthetic_record(), build_info(), none, kId);
  const auto b = crash::build_report(crash::synthetic_record(), build_info(), none, kId);
  REQUIRE(a.ok());
  CHECK(a.value() == b.value());
  CHECK(a.value().find('\n') == std::string::npos);
}

TEST_CASE("a report over 256 KiB is not written", "[cap:hefesto-product-operations][req:Operations input limits]") {
  auto build = build_info();
  build.gpu_driver = std::string(crash::kReportLimit, 'x');
  const crash::NullSymbolizer none;
  const auto r = crash::build_report(crash::synthetic_record(), build, none, kId);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == crash::codes::kReportTooLarge);
  CHECK(r.error().text.find("256 KiB") != std::string::npos);
}

TEST_CASE("Hefesto's own modules are recognised by name", STORE_TAGS) {
  CHECK(crash::is_hefesto_module("hefesto"));
  CHECK(crash::is_hefesto_module("hefesto-cli"));
  CHECK(crash::is_hefesto_module("hefesto-simd"));
  CHECK(crash::is_hefesto_module("libhefesto_core.dylib"));
  CHECK_FALSE(crash::is_hefesto_module("libc.so.6"));
  CHECK_FALSE(crash::is_hefesto_module("hefesto_ops_tests"));
  REQUIRE(crash::code_index("CMD-USAGE-001").has_value());
  CHECK(hefesto::diag::code_table()[*crash::code_index("CMD-USAGE-001")].code == "CMD-USAGE-001");
  CHECK_FALSE(crash::code_index("NOPE-NOPE-001").has_value());
}

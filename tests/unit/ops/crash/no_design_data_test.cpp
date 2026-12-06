// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scenario "No design data in crash reports" (capability
// hefesto-product-operations "Opt-in crash reporting"; openspec/changes/
// m13-operations tasks.md 5.6, design D2, Q-TAPEOUT-132): a child process
// edits cell secret_adc with label secret_net in a project under
// secret_dir, runs commands whose diagnostics name them, then crashes. The
// raw record and the JSON report built from it contain none of those
// strings, nor the user name. Built into hefesto_ops_platform_tests (it
// forks and links the CLI); Linux and macOS.
//
// Owner: CRASH.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include <pwd.h>
#include <unistd.h>

#include "hefesto/ops/crash/raw_record.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "hefesto/ops/crash/store.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform_ops/symbolizer.hpp"
#include "support/crash_child.hpp"

namespace crash = hefesto::ops::crash;
namespace optest = hefesto::ops::test;

#define CRASH_TAGS "[cap:hefesto-product-operations][req:Opt-in crash reporting]"

namespace {

std::vector<std::string> secrets() {
  std::vector<std::string> out = {"secret_adc", "secret_net", "secret_dir"};
  std::string user;
  if (const passwd* pw = ::getpwuid(::getuid()); pw != nullptr && pw->pw_name != nullptr) {
    user = pw->pw_name;
  }
  // A very short user name could match unrelated bytes by chance.
  if (user.size() >= 4) {
    out.push_back(user);
  }
  return out;
}

void check_free_of_secrets(const std::string& bytes, std::string_view what) {
  for (const auto& secret : secrets()) {
    INFO(what << " must not contain " << secret);
    CHECK(bytes.find(secret) == std::string::npos);
  }
}

}  // namespace

TEST_CASE("No design data in crash reports", CRASH_TAGS) {
  // GIVEN a crash while editing cell secret_adc
  const auto project = optest::scratch_root("ndd-project") / "secret_dir";
  std::filesystem::create_directories(project);
  const auto child = optest::run_crashing_child("ndd", optest::CrashHow::null_dereference,
                                                optest::backup_script("secret_adc", "secret_net", project));
  REQUIRE(child.signalled);
  REQUIRE(std::filesystem::exists(child.raw_file));
  const std::string raw = optest::read_file(child.raw_file);
  const auto record = crash::validate_raw(std::as_bytes(std::span{raw.data(), raw.size()}));
  REQUIRE(record.ok());
  CHECK(record.value().body.header.code_count > 0);  // diagnostics naming the secrets were raised
  check_free_of_secrets(raw, "the raw record");
  // WHEN the crash report is generated
  hefesto::platform::LocalFileSystem fs;
  crash::Store store{fs, child.root};
  const auto symbolizer = hefesto::platform_ops::make_dladdr_symbolizer();
  CHECK(store.process_pending(crash::this_build(), *symbolizer, "").empty());
  const auto reports = store.list();
  REQUIRE(reports.ok());
  REQUIRE(reports.value().size() == 1);
  const auto json = store.show(reports.value().front().id);
  REQUIRE(json.ok());
  // THEN it does not contain secret_adc or any geometry
  check_free_of_secrets(json.value(), "the JSON report");
  CHECK(json.value().find("rect") == std::string::npos);
  CHECK(json.value().find("<< ") == std::string::npos);
  std::filesystem::remove_all(child.root);
  std::filesystem::remove_all(project.parent_path());
}

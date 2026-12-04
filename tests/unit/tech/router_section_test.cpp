// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `router` section (tech-file-format "Router technology section
// grammar", Q-LEGACY-150): the channel router was removed from scope on
// 2026-12-03, but the section is still parsed and checked with Magic's
// RtrTechLine messages, in both magic-compat modes, and never fails a load.
// Owner: TECH.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "reference_data.hpp"
#include "tech_fixture.hpp"

namespace tech = hefesto::tech;
using tech::test::LoadRun;
using tech::test::load;
using tech::test::tiny;

namespace {

LoadRun load_router(const std::string& body, bool magic_compat) {
  return load(tiny() + "router\n" + body + "end\n", magic_compat);
}

std::size_t router_messages(const LoadRun& run) {
  std::size_t n = 0;
  for (const auto& d : run.diagnostics) {
    n += d.code == "TECH-ROUTER-001" ? 1U : 0U;
  }
  return n;
}

// Loads `file` in one magic-compat mode; true when it loads with no router message.
bool loads_without_router_messages(const std::filesystem::path& file, bool magic_compat) {
  hefesto::platform::LocalFileSystem local;
  hefesto::diag::CollectingSink sink;
  tech::LoadOptions options;
  options.magic_compat = magic_compat;
  const auto loaded = tech::load_technology(local, file.string(), options, sink);
  for (const auto& d : sink.snapshot()) {
    if (d.code == "TECH-ROUTER-001" || d.severity == hefesto::diag::Severity::error) {
      UNSCOPED_INFO(file.filename().string() << ": " << d.code << ": " << d.text);
      if (d.code == "TECH-ROUTER-001") {
        return false;
      }
    }
  }
  return loaded.ok();
}

}  // namespace

TEST_CASE("scmos router section", "[cap:tech-file-format][req:Router technology section grammar]") {
  for (const bool compat : {true, false}) {
    const LoadRun run = load_router(
        "    layer1 metal1 3 allm1 3\n    layer2 metal2 3 m2 4 poly,ndiff 1\n    contacts m2c 4\n    gridspacing 8\n",
        compat);
    REQUIRE(run.ok());
    CHECK(router_messages(run) == 0);
    // The lines stay in the raw section (plot reads the layer widths).
    const auto& sections = run.t().raw_sections();
    REQUIRE_FALSE(sections.empty());
    CHECK(sections.back().name == "router");
    CHECK(sections.back().lines.size() == 4);
  }
}

TEST_CASE("Negative separation ignored", "[cap:tech-file-format][req:Router technology section grammar]") {
  for (const bool compat : {true, false}) {
    const LoadRun run = load_router("    layer1 metal1 3 poly -1\n", compat);
    REQUIRE(run.ok());  // RtrTechLine never rejects a line
    CHECK(run.says("Layer1 obstacle separation must be positive; -1 is illegal."));
    CHECK(router_messages(run) == 1);
  }
}

TEST_CASE("router section errors use Magic's messages and never fail the load",
          "[cap:tech-file-format][req:Router technology section grammar]") {
  const std::vector<std::pair<std::string, std::string>> cases = {
      {"    layer1 metal1\n", "Wrong number of arguments in router layer1 statement."},
      {"    layer2 metal2 0\n", "Layer2 width must be positive; 0 is illegal."},
      {"    layer2 metal2 3 poly -2\n", "Layer2 obstacle separation must be positive: -2 is illegal."},
      {"    layer1 metal1 3 poly 1 ndiff\n", "Wrong number of arguments in router layer1 statement."},
      {"    contacts m2c 4 1\n", "Wrong number of arguments in router contacts statement."},
      {"    contacts m2c -4\n", "Contact width must be positive; -4 is illegal."},
      {"    contacts m2c 4 x 0\n", "Metal contact surround \"x\" isn't integral."},
      {"    contacts m2c 4 0 -1\n", "Poly contact surround \"-1\" mustn't be negative."},
      {"    gridspacing 0\n", "Gridspacing must be positive; 0 is illegal."},
      {"    gridspacing 8 8\n", "Wrong number of arguments in router gridspacing statement."},
      {"    bogus 1\n", "Unknown router statement \"bogus\"."},
  };
  for (const bool compat : {true, false}) {
    for (const auto& [body, message] : cases) {
      CAPTURE(compat, body);
      const LoadRun run = load_router(body, compat);
      CHECK(run.ok());
      CHECK(run.says(message));
      CHECK(router_messages(run) == 1);
    }
  }
}

TEST_CASE("complete obstacle pairs are read before an odd trailing field is reported",
          "[cap:tech-file-format][req:Router technology section grammar]") {
  const LoadRun run = load_router("    layer1 metal1 3 poly -1 ndiff\n", true);
  REQUIRE(run.ok());
  CHECK(run.says("Layer1 obstacle separation must be positive; -1 is illegal."));
  CHECK(run.says("Wrong number of arguments in router layer1 statement."));
  CHECK(router_messages(run) == 2);
}

TEST_CASE("an unknown router type name is reported and the load goes on",
          "[cap:tech-file-format][req:Router technology section grammar]") {
  for (const bool compat : {true, false}) {
    const LoadRun run = load_router("    layer1 nosuchtype 3\n", compat);
    CHECK(run.ok());
    CHECK(run.says("nosuchtype"));
    CHECK(router_messages(run) == 0);
  }
}

TEST_CASE("the reference technology files load with their router sections",
          "[cap:tech-file-format][req:Router technology section grammar]") {
  std::vector<std::filesystem::path> files;
  for (const auto& file : {hefesto::test::pinned_sky130a_tech(), hefesto::test::pinned_gf180mcud_tech(),
                           hefesto::test::pinned_ihp_sg13g2_tech()}) {
    if (file) {
      files.push_back(*file);
    }
  }
  if (std::filesystem::exists(HEFESTO_SCMOS_TECH)) {
    files.emplace_back(HEFESTO_SCMOS_TECH);  // the only one with a non-empty router section
  }
  if (files.empty()) {
    SKIP("no reference technology file (scripts/fetch_pdk.py; build/ref/magic for scmos)");
  }
  for (const auto& file : files) {
    for (const bool compat : {true, false}) {
      CAPTURE(file.string(), compat);
      CHECK(loads_without_router_messages(file, compat));
    }
  }
}

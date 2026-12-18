// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M10 digital-flow scaffold (openspec/changes/m10-digital-flow tasks.md 2.1,
// 2.2): the digital code area and CORE-NOTIMPL-012 exist, every DIGITAL code
// of design D19 is declared, `block` and `flow` are registered with every
// subcommand of Q-DIGITAL-11 and `help block` / `help flow` list them, and
// round 3 (tasks.md 16.3) retired CORE-NOTIMPL-012: every subcommand is
// landed and the code's row stays, never reused.
//
// Owner: SCAFFOLD.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <string_view>

#include "digital_fixture.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/cmd/commands.hpp"
#include "hefesto/digital/codes.hpp"

namespace diag = hefesto::diag;
namespace digital = hefesto::digital;
namespace codes = hefesto::digital::codes;
using hefesto::digital::test::Session;

#define BLOCK_COMMANDS "[cap:digital-flow-block-import][req:Block commands]"
#define FLOW_COMMANDS "[cap:digital-flow-run][req:Flow commands]"

TEST_CASE("CORE-NOTIMPL-012 is retired and the digital code area is declared", "[m10-digital-scaffold]") {
  const auto code = diag::find_code("CORE-NOTIMPL-012");
  REQUIRE(code.has_value());  // the row stays: a retired code is never reused
  CHECK(code->severity == diag::Severity::error);
  CHECK(code->summary.starts_with("Retired in M10, never reused."));
  const auto area = diag::find_code_area("digital");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "DIGITAL");
  CHECK(area->doc == "docs/diagnostics/codes/digital.md");
}

TEST_CASE("every DIGITAL code of design D19 is declared", "[m10-digital-scaffold]") {
  for (const std::string_view c :
       {codes::kNoLef, codes::kBadManifest, codes::kPathOutside, codes::kAbstractOnly, codes::kNoLefMacro,
        codes::kNoGdsTop, codes::kMismatch, codes::kBlockEdit, codes::kAttachmentHash, codes::kPreprocessor,
        codes::kDesktopOnly, codes::kShadowed, codes::kBadName, codes::kUpdateStopped, codes::kUnlabelledPin,
        codes::kSubcellClash, codes::kOtherPdk, codes::kBlockLimit, codes::kOffGrid, codes::kBadOrientation,
        codes::kHaloIntrusion, codes::kSupplyUnconnected, codes::kSupplyWrongNet, codes::kSupplyShort,
        codes::kConnectionsChanged, codes::kPdnPairing, codes::kStrapBend, codes::kConfigParse,
        codes::kConfigSeveral, codes::kConfigType, codes::kConfigUnknownKey, codes::kConfigReadOnly,
        codes::kRunDesktopOnly, codes::kInstallUnusable, codes::kUntestedVersion, codes::kPdkMissing,
        codes::kPdkCommit, codes::kRunActive, codes::kConsent, codes::kRoot, codes::kHeadless, codes::kResumeChanged,
        codes::kRerunDiff, codes::kRunLimit, codes::kLoginEnv, codes::kPdkNotEnabled, codes::kMalformedReport,
        codes::kResultOffGrid, codes::kNoLocation, codes::kDifferentDesigns, codes::kResultLimit,
        codes::kLayoutDiff, codes::kExportNoGds, codes::kPreExportError, codes::kNoPorts,
        codes::kPreExportWarning, codes::kOutputExists}) {
    INFO(c);
    CHECK(diag::find_code(c).has_value());
  }
  // 57 of design D19, plus round 2's DIGITAL-CONFIG-057, -058 (CONFIG) and DIGITAL-RUN-012 (RUN: run notes).
  CHECK(diag::find_code_area("digital")->codes.size() == 60);
}

// Regression: the table row said error while the spec and the emit site say
// "warning DIGITAL-PLACE-031" (Q-DIGITAL-31).
TEST_CASE("DIGITAL-PLACE-031 is a warning in the code table",
          "[cap:digital-flow-mixed-signal][req:Supply hookup]") {
  const auto code = diag::find_code(codes::kPdnPairing);
  REQUIRE(code.has_value());
  CHECK(code->severity == diag::Severity::warning);
}

TEST_CASE("block and flow are registered once with the subcommands of Q-DIGITAL-11", BLOCK_COMMANDS) {
  hefesto::cmd::CommandRegistry registry;
  REQUIRE(digital::register_commands(registry));
  CHECK_FALSE(digital::register_commands(registry));  // duplicates
  CHECK(registry.find("block") != nullptr);
  CHECK(registry.find("flow") != nullptr);
  const auto block = digital::block_subcommands();
  for (const std::string_view sub : {"import", "update", "detach", "list", "info", "representation", "place", "halo",
                                     "supply", "check", "symbol", "export", "pdn"}) {
    INFO(sub);
    CHECK(std::find(block.begin(), block.end(), sub) != block.end());
  }
  CHECK(std::find(block.begin(), block.end(), "extraction") != block.end());  // Q-DIGITAL-97 (round 3)
  CHECK(block.size() == 14);
}

TEST_CASE("flow lists every subcommand of Q-DIGITAL-11", FLOW_COMMANDS) {
  const auto flow = digital::flow_subcommands();
  for (const std::string_view sub : {"install", "design", "config", "macro", "run", "resume", "cancel", "status",
                                     "runs", "keep", "label", "delete", "cleanup", "results", "report", "compare",
                                     "open"}) {
    INFO(sub);
    CHECK(std::find(flow.begin(), flow.end(), sub) != flow.end());
  }
  CHECK(flow.size() == 17);
}

TEST_CASE("help block and help flow list the subcommands", BLOCK_COMMANDS) {
  Session s{/*magic_compat=*/false};  // Hefesto commands are listed with magic-compat off
  const std::string block = hefesto::digital::test::printed(s.run("help block"));
  for (const std::string_view sub : digital::block_subcommands()) {
    INFO(sub);
    CHECK(block.find(std::string{sub}) != std::string::npos);
  }
  CHECK(block.find("block import <source>") != std::string::npos);
  const std::string flow = hefesto::digital::test::printed(s.run("help flow"));
  for (const std::string_view sub : digital::flow_subcommands()) {
    INFO(sub);
    CHECK(flow.find(std::string{sub}) != std::string::npos);
  }
}

TEST_CASE("every flow subcommand is landed: none answers CORE-NOTIMPL-012", FLOW_COMMANDS) {
  for (const bool compat : {true, false}) {
    Session s{compat};
    // Round 2 landed them all: CONFIG (design, config, macro; tasks.md 8.3-8.4), RUN (install ... cleanup; 9.10)
    // and RESULTS (results, report, compare, open; 11.9). Without arguments each answers a usage error.
    for (const std::string_view sub : digital::flow_subcommands()) {
      INFO(sub);
      const auto result = s.run("flow " + std::string{sub});
      CHECK_FALSE(result.ok());
      CHECK(hefesto::digital::test::first_error_code(result) == "CMD-USAGE-001");
    }
    const auto bare = s.run("block");
    CHECK_FALSE(bare.ok());
    CHECK(hefesto::digital::test::first_error_code(bare) == "CMD-USAGE-001");
  }
}

// Task 16.3: no `block` or `flow` subcommand answers the retired code, in
// either magic-compat mode, with or without arguments.
TEST_CASE("no block or flow subcommand answers CORE-NOTIMPL-012", BLOCK_COMMANDS) {
  for (const bool compat : {true, false}) {
    Session s{compat, /*in_memory=*/true};
    for (const std::string_view sub : digital::block_subcommands()) {
      for (const std::string& args : {std::string{}, std::string{" x"}, std::string{" x y z"}}) {
        INFO("block " << sub << args);
        const auto result = s.run("block " + std::string{sub} + args);
        CHECK(hefesto::digital::test::first_error_code(result) != "CORE-NOTIMPL-012");
      }
    }
    for (const std::string_view sub : digital::flow_subcommands()) {
      INFO("flow " << sub);
      CHECK(hefesto::digital::test::first_error_code(s.run("flow " + std::string{sub} + " x")) != "CORE-NOTIMPL-012");
    }
  }
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sign-off, seal-ring and fill ports and their stubs
// (openspec/changes/m13-tapeout-shuttle/design.md D4; Q-TAPEOUT-25,
// Q-TAPEOUT-26): no stub can make a package ready, and the scripted ports
// return what a test gives them. The ports take no magic-compat setting
// (this capability has no compat branch), so their results are the same in
// both modes by construction.
//
// Owner: SCAFFOLD. INTEGRATION extended the never-ready test to the seven
// built-in profiles (task 2.3).

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/shuttle/codes.hpp"
#include "hefesto/tapeout/shuttle/ports/scripted_ports.hpp"
#include "hefesto/tapeout/shuttle/ports/shuttle_ports.hpp"
#include "hefesto/tapeout/shuttle/ports/signoff_adapter.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/tech/technology.hpp"

namespace diag = hefesto::diag;
namespace shuttle = hefesto::tapeout::shuttle;

#define READINESS_TAGS "[cap:tapeout-shuttle-packages][req:Submission readiness summary]"
#define ASSEMBLY_TAGS "[cap:tapeout-shuttle-packages][req:Final layout assembly]"

namespace {

shuttle::CheckItem check(std::string id, std::string name,
                         shuttle::CheckSeverity severity = shuttle::CheckSeverity::error) {
  shuttle::CheckItem item;
  item.id = std::move(id);
  item.program_name = std::move(name);
  item.severity = severity;
  return item;
}

// A few profiles shaped like the programs' (PROFILE's built-in data
// replaces them in INTEGRATION): Tiny Tapeout, ChipFoundry with external
// and non-gating items, IHP with seal ring and fill, and one without checks.
std::vector<shuttle::ProgramProfile> sample_profiles() {
  shuttle::ProgramProfile tt;
  tt.id = "tinytapeout-sky130A";
  tt.version = 1;
  tt.checks = {check("magic-drc", "Magic DRC"), check("klayout-feol", "KLayout FEOL"),
               check("klayout-beol", "KLayout BEOL"), check("pin-check", "Pin check")};

  shuttle::ProgramProfile cf;
  cf.id = "chipfoundry-caravel";
  cf.version = 1;
  cf.aliases = {"caravel-user-project"};
  cf.checks = {check("topcell_check", "topcell_check"), check("gpio_defines", "gpio_defines"),
               check("magic_drc", "magic_drc", shuttle::CheckSeverity::warning), check("lvs", "lvs")};
  cf.checks[1].external = "https://github.com/chipfoundry/cf-precheck";

  shuttle::ProgramProfile ihp;
  ihp.id = "ihp-openmpw";
  ihp.version = 1;
  ihp.requirements.seal_ring = true;
  ihp.requirements.fill = true;
  ihp.requirements.lvs = true;
  ihp.requirements.seal_ring_cell = {"sealring*"};
  ihp.requirements.fill_cell = {"*_fill", "filler*"};
  ihp.checks = {check("klayout-drc", "KLayout SG13G2 DRC"), check("lvs", "LVS")};

  shuttle::ProgramProfile empty;
  empty.id = "empty";
  return {tt, cf, ihp, empty};
}

shuttle::SignoffRequest request_for(const shuttle::ProgramProfile& profile) {
  shuttle::SignoffRequest request;
  request.gds = "out/gds/top.gds";
  request.gds_sha256 = std::string(64, '0');
  request.pdk_pin = "sky130A@0000";
  request.profile = profile;
  return request;
}

struct Layout {
  hefesto::editor::EditorState editor;
  hefesto::db::CellDef* top = nullptr;

  Layout() {
    editor.technology = hefesto::tech::builtin_technology();
    top = editor.cells.create("top", editor.technology->plane_count()).value();
  }
};

}  // namespace

TEST_CASE("the stub sign-off summary is never ready", READINESS_TAGS) {
  shuttle::StubSignoffPort port;
  for (const auto& profile : sample_profiles()) {
    INFO(profile.id);
    const auto outcome = port.run(request_for(profile), shuttle::CancelToken{});
    REQUIRE(outcome.ok());
    const shuttle::SignoffSummary& summary = outcome.value();
    CHECK_FALSE(summary.ready);
    CHECK(summary.reason == "sign-off checklist not available in this build");
    CHECK(summary.profile_id == profile.id);
    CHECK(summary.profile_version == profile.version);
    REQUIRE(summary.items.size() == profile.checks.size());
    for (std::size_t i = 0; i < summary.items.size(); ++i) {
      CHECK(summary.items[i].id == profile.checks[i].id);
      CHECK(summary.items[i].program_name == profile.checks[i].program_name);
      CHECK(summary.items[i].severity == profile.checks[i].severity);
      CHECK(summary.items[i].result == shuttle::CheckResult::not_run);
      CHECK_FALSE(summary.items[i].stale);
    }
    REQUIRE(summary.diagnostics.size() == 1);
    CHECK(summary.diagnostics.front().code == shuttle::codes::kSignoffUnavailable);
    CHECK(summary.diagnostics.front().severity == diag::Severity::warning);
  }
}

TEST_CASE("the stub sign-off summary is never ready for any built-in profile", READINESS_TAGS) {
  const auto embedded = shuttle::embedded_profiles();
  REQUIRE(embedded.size() == 7);
  shuttle::StubSignoffPort port;
  for (const shuttle::EmbeddedProfile& asset : embedded) {
    INFO(asset.name);
    const auto profile = shuttle::read_profile(asset.json);
    REQUIRE(profile.ok());
    REQUIRE_FALSE(profile.value().checks.empty());
    const auto outcome = port.run(request_for(profile.value()), shuttle::CancelToken{});
    REQUIRE(outcome.ok());
    CHECK_FALSE(outcome.value().ready);
    REQUIRE(outcome.value().items.size() == profile.value().checks.size());
    for (const auto& item : outcome.value().items) {
      CHECK(item.result == shuttle::CheckResult::not_run);
    }
  }
}

TEST_CASE("a cancelled stub sign-off run is still not ready", READINESS_TAGS) {
  std::atomic<bool> cancelled{true};
  shuttle::StubSignoffPort port;
  const auto outcome = port.run(request_for(sample_profiles().front()), shuttle::CancelToken{&cancelled});
  REQUIRE(outcome.ok());
  CHECK_FALSE(outcome.value().ready);
}

TEST_CASE("check results have the summary names", READINESS_TAGS) {
  CHECK(shuttle::check_result_name(shuttle::CheckResult::pass) == "pass");
  CHECK(shuttle::check_result_name(shuttle::CheckResult::fail) == "fail");
  CHECK(shuttle::check_result_name(shuttle::CheckResult::waived) == "waived");
  CHECK(shuttle::check_result_name(shuttle::CheckResult::not_run) == "not-run");
  CHECK(shuttle::check_result_name(shuttle::CheckResult::external) == "external");
}

TEST_CASE("the scripted sign-off port returns its summary and records the request", READINESS_TAGS) {
  const auto profile = sample_profiles().front();
  shuttle::SignoffSummary ready = shuttle::not_run_summary(profile, "");
  ready.ready = true;
  for (auto& item : ready.items) {
    item.result = shuttle::CheckResult::pass;
  }
  shuttle::ScriptedSignoffPort port{ready};
  CHECK(port.calls() == 0);
  CHECK_FALSE(port.last_request().has_value());
  const auto outcome = port.run(request_for(profile), shuttle::CancelToken{});
  REQUIRE(outcome.ok());
  CHECK(outcome.value().ready);
  CHECK(outcome.value().items == ready.items);
  CHECK(port.calls() == 1);
  REQUIRE(port.last_request().has_value());
  CHECK(port.last_request()->gds == "out/gds/top.gds");
  CHECK(port.last_request()->profile == profile);

  shuttle::ScriptedSignoffPort failing{diag::make_native(shuttle::codes::kSignoffUnavailable, "down")};
  const auto failed = failing.run(request_for(profile), shuttle::CancelToken{});
  REQUIRE_FALSE(failed.ok());
  CHECK(failed.error().text == "down");
}

TEST_CASE("the stub ports are unavailable and the default ports are the stubs", ASSEMBLY_TAGS) {
  for (const auto& ports : {shuttle::stub_ports(), shuttle::default_ports()}) {
    REQUIRE(ports.signoff != nullptr);
    REQUIRE(ports.seal_ring != nullptr);
    REQUIRE(ports.fill != nullptr);
    CHECK_FALSE(ports.seal_ring->available());
    CHECK_FALSE(ports.fill->available());
  }
  const auto summary = shuttle::stub_ports().signoff->run(request_for(sample_profiles().front()), shuttle::CancelToken{});
  REQUIRE(summary.ok());
  CHECK_FALSE(summary.value().ready);
  // Round 3 (task 11.1): the default sign-off port is the checklist adapter;
  // on a file it cannot read it fails, which the export reports as every
  // item not-run (never ready).
  const auto ports = shuttle::default_ports();
  CHECK(dynamic_cast<const shuttle::ChecklistSignoffPort*>(ports.signoff.get()) != nullptr);
  CHECK_FALSE(ports.signoff->run(request_for(sample_profiles().front()), shuttle::CancelToken{}).ok());
}

TEST_CASE("the stub seal-ring port stops a required seal ring with TAPEOUT-SHUTTLE-001", ASSEMBLY_TAGS) {
  Layout layout;
  shuttle::StubSealRingPort port;
  const auto profiles = sample_profiles();
  const auto& ihp = profiles[2];
  const auto placed = port.place(*layout.top, ihp, shuttle::Slot{"die", 100.0, 100.0, {}, {}});
  REQUIRE_FALSE(placed.ok());
  CHECK(placed.error().code == shuttle::codes::kSealRingUnavailable);
  CHECK(placed.error().severity == diag::Severity::error);
  CHECK(placed.error().text ==
        "seal ring required by ihp-openmpw: the seal ring generator is not available in this build and no cell "
        "matches sealring*");
  const auto none = port.place(*layout.top, profiles[3], shuttle::Slot{});
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().text.ends_with("no cell matches (no pattern)"));
}

TEST_CASE("the stub fill port stops required fill with TAPEOUT-SHUTTLE-002", ASSEMBLY_TAGS) {
  Layout layout;
  shuttle::StubFillPort port;
  const auto ihp = sample_profiles()[2];
  const auto ensured = port.ensure(*layout.top, ihp);
  REQUIRE_FALSE(ensured.ok());
  CHECK(ensured.error().code == shuttle::codes::kFillUnavailable);
  CHECK(ensured.error().text ==
        "fill required by ihp-openmpw: the fill generator is not available in this build and no cell matches "
        "*_fill, filler*");
}

TEST_CASE("the scripted seal-ring and fill ports return what they are given", ASSEMBLY_TAGS) {
  Layout layout;
  const auto ihp = sample_profiles()[2];
  shuttle::ScriptedSealRingPort ring{true};
  CHECK(ring.available());
  REQUIRE(ring.place(*layout.top, ihp, shuttle::Slot{"1x1", {}, {}, {}, {}}).ok());
  CHECK(ring.placed_slots() == std::vector<std::string>{"1x1"});
  shuttle::ScriptedSealRingPort broken{false, diag::make_native(shuttle::codes::kSealRingUnavailable, "no")};
  CHECK_FALSE(broken.available());
  CHECK_FALSE(broken.place(*layout.top, ihp, shuttle::Slot{}).ok());

  shuttle::ScriptedFillPort fill{true, shuttle::FillState::regenerated};
  const auto state = fill.ensure(*layout.top, ihp);
  REQUIRE(state.ok());
  CHECK(state.value() == shuttle::FillState::regenerated);
  CHECK(fill.calls() == 1);
  shuttle::ScriptedFillPort fill_error{false, shuttle::FillState::fresh,
                                       diag::make_native(shuttle::codes::kFillUnavailable, "no")};
  CHECK_FALSE(fill_error.ensure(*layout.top, ihp).ok());
}

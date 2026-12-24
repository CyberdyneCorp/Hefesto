// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The checklist's reading of the shuttle change's program profiles
// (openspec/changes/m13-tapeout-signoff tasks.md 18.1; design D4,
// Q-TAPEOUT-27, -65, -320). Native: one behaviour in both magic-compat
// modes (no mode is read).
//
// Owner: MODEL (round 3).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "hefesto/tapeout/signoff/profile/program.hpp"
#include "hefesto/tapeout/signoff/run/order.hpp"

namespace so = hefesto::tapeout::signoff;

namespace {

constexpr const char* kTag = "[cap:tapeout-signoff-checklist][req:Checklist profiles]";

const so::ItemSpec* find(const so::ChecklistProfile& p, std::string_view id) {
  const auto it = std::find_if(p.checks.begin(), p.checks.end(), [id](const so::ItemSpec& s) { return s.id == id; });
  return it == p.checks.end() ? nullptr : &*it;
}

so::ChecklistProfile builtin(std::string_view id) {
  auto found = so::find_builtin_program_profile(id);
  REQUIRE(found.has_value());
  REQUIRE(found->ok());
  CHECK_FALSE(found->value().json.empty());
  return found->value().profile;
}

}  // namespace

TEST_CASE("every built-in program profile maps to a valid checklist profile", kTag) {
  const auto ids = so::builtin_program_profile_ids();
  CHECK(std::find(ids.begin(), ids.end(), "tinytapeout-sky130A") != ids.end());
  CHECK(std::find(ids.begin(), ids.end(), "waferspace-gf180mcu") != ids.end());
  CHECK(std::is_sorted(ids.begin(), ids.end()));
  for (const auto& id : ids) {
    INFO(id);
    const auto profile = builtin(id);
    CHECK(profile.id == id);
    CHECK(so::validate(profile).ok());
  }
  CHECK_FALSE(so::find_builtin_program_profile("no-such-program").has_value());
  CHECK_FALSE(so::find_builtin_program_profile("generic-sky130").has_value());
}

TEST_CASE("the Tiny Tapeout sky130A program profile maps its checks to checklist items", kTag) {
  const auto p = builtin("tinytapeout-sky130A");
  CHECK(p.pdk.family == "sky130");
  CHECK(p.pdk.variants == std::vector<std::string>{"sky130A"});
  CHECK(p.top.pattern == "tt_um_*");
  CHECK(p.top.equals_file_stem);
  CHECK(p.requirements.origin_zero);
  CHECK(p.requirements.dbu_0_001);
  CHECK(p.layers.boundary == "prBoundary.boundary");
  // Forbidden met5 by its numbers; power pins without the optional VAPWR.
  CHECK(std::find(p.layers.forbidden.begin(), p.layers.forbidden.end(), "72/20") != p.layers.forbidden.end());
  CHECK(p.layers.power_pins == std::vector<std::string>{"VGND", "VDPWR"});
  CHECK(std::find(p.layers.pin_layers.begin(), p.layers.pin_layers.end(), "met4.pin") != p.layers.pin_layers.end());
  REQUIRE(find(p, "boundary") != nullptr);  // boundary-check
  CHECK_FALSE(find(p, "boundary")->waivable);
  CHECK(find(p, "boundary")->program_name == "Boundary check");
  CHECK(find(p, "layers") != nullptr);       // layer-check
  CHECK(find(p, "cell-names") != nullptr);   // cell-name-check
  CHECK(find(p, "pins") != nullptr);         // pin-check
  CHECK(find(p, "power-pins") != nullptr);   // power-pin-check
  CHECK(find(p, "magic-drc")->severity == so::Severity::blocking);
  const so::ItemSpec* feol = find(p, "klayout:klayout-feol");
  REQUIRE(feol != nullptr);
  REQUIRE(feol->deck.has_value());
  CHECK(feol->deck->deck_path == "tech-files/sky130A_mr.drc");
  const std::vector<std::pair<std::string, std::string>> variables{{"feol", "true"}, {"thr", "1"}};
  CHECK(feol->deck->variables == variables);
  CHECK(feol->category == so::Category::drc);
  const so::ItemSpec* verilog = find(p, "verilog-syntax-check");
  REQUIRE(verilog != nullptr);
  CHECK_FALSE(verilog->external.empty());
  // Not required by the program and not listed: left out.
  CHECK(find(p, "seal-ring") == nullptr);
  CHECK(find(p, "lvs") == nullptr);
  // run_order puts the required items 1-3 first.
  const auto order = so::run_order(p);
  REQUIRE(order.size() >= 3);
  CHECK(order[0].id == "top-cell");
  CHECK(order[1].id == "top-name");
  CHECK(order[2].id == "units-origin");
}

TEST_CASE("a program that requires a seal ring and fill gets those items", kTag) {
  const auto p = builtin("waferspace-gf180mcu");
  CHECK(p.requirements.seal_ring);
  CHECK(p.requirements.fill);
  CHECK(p.requirements.seal_ring_cell == "*sealring*");
  REQUIRE(find(p, "seal-ring") != nullptr);
  REQUIRE(find(p, "fill") != nullptr);
  CHECK(find(p, "magic-drc")->severity == so::Severity::warning);  // wafer.space ignores Magic DRC
  CHECK(find(p, "top-cell") != nullptr);                           // check-top-level
  CHECK(find(p, "boundary") != nullptr);                           // check-size
  CHECK(find(p, "zero-area") != nullptr);                          // zero-area-polygons
  REQUIRE(p.slots.size() == 4);
  CHECK(p.slots[0].name == "1x1");
  CHECK(p.slots[0].width_um == 3932.0);
}

TEST_CASE("a program profile file is read by the shuttle reader, with the checklist's optional fields", kTag) {
  const std::string text = R"({
    "id": "my-program", "version": 2, "title": "Mine",
    "pdk": {"family": "sky130", "variants": ["sky130A"]},
    "slots": [{"name": "1x1", "width_um": 100, "height_um": 100}],
    "top": {"literal": ["chip"]},
    "layers": {"valid": [], "forbidden": [{"name": "met5.drawing", "layer": 72, "datatype": 20}]},
    "requires": {"lvs": true},
    "checks": [
      {"id": "layer-check", "program_name": "Layers", "severity": "error", "waivable": false},
      {"id": "layer-check", "program_name": "Layers again", "severity": "warning"},
      {"id": "feol", "program_name": "FEOL", "severity": "error",
       "klayout": {"deck": "libs.tech/klayout/drc/sky130A_mr.drc", "variables": [{"name": "feol", "value": "true"}]},
       "title": "My FEOL", "informational": ["cat.info"]}
    ],
    "package": [],
    "manufacturing_grid_nm": 10,
    "seal_ring": {"marker_layer": "167/5", "cells": ["my_seal"]},
    "pin_template": "def/x.def",
    "cell_names": {"max_length": 32, "prefix": "top"}
  })";
  CHECK(so::is_program_profile_text(text));
  const auto parsed = so::parse_profile(text);  // the general reader routes it
  REQUIRE(parsed.ok());
  const so::ChecklistProfile& p = parsed.value();
  CHECK(p.id == "my-program");
  CHECK(p.version == 2);
  CHECK(p.top.literal == "chip");
  CHECK(p.manufacturing_grid_nm == 10);
  REQUIRE(p.seal_ring.has_value());
  CHECK(p.seal_ring->cells == std::vector<std::string>{"my_seal"});
  CHECK(p.pin_template == "def/x.def");
  REQUIRE(p.cell_names.has_value());
  CHECK(p.cell_names->max_length == 32U);
  // The second check for the layer item is left out.
  CHECK(std::count_if(p.checks.begin(), p.checks.end(), [](const so::ItemSpec& s) { return s.id == "layers"; }) == 1);
  CHECK(find(p, "layers")->program_name == "Layers");
  const so::ItemSpec* feol = find(p, "klayout:feol");
  REQUIRE(feol != nullptr);
  CHECK(feol->title == "My FEOL");
  CHECK(feol->deck->informational == std::vector<std::string>{"cat.info"});
  REQUIRE(find(p, "lvs") != nullptr);  // required, not listed: added
  CHECK(find(p, "lvs")->severity == so::Severity::blocking);
  CHECK_FALSE(so::is_program_profile_text(R"({"id": "x", "version": 1, "pdk": {"family": "sky130"}})"));
}

TEST_CASE("a program profile refused by the shuttle reader or the checklist rules is refused", kTag) {
  // The shuttle reader's schema error.
  auto bad = so::parse_profile(R"({"id": "p", "version": 1, "pdk": {"family": "sky130"}, "package": [],
                                   "top": {"pattern": "*"}, "checks": [{"id": "x", "severity": "fatal"}]})");
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.error().code == "TAPEOUT-SIGNOFF-004");
  // A reserved -rd name (Q-TAPEOUT-61) in a program deck.
  bad = so::parse_profile(R"({"id": "p", "version": 1, "pdk": {"family": "sky130"}, "package": [],
                              "top": {"pattern": "*"}, "checks": [{"id": "d", "program_name": "D", "klayout": {"deck": "x.drc",
                                          "variables": [{"name": "input", "value": "a.gds"}]}}]})");
  REQUIRE_FALSE(bad.ok());
  INFO(bad.error().text);
  CHECK(bad.error().code == "TAPEOUT-SIGNOFF-005");
}

TEST_CASE("program check ids map to the checklist's stable ids", kTag) {
  CHECK(so::checklist_item_id("boundary-check") == "boundary");
  CHECK(so::checklist_item_id("check-size") == "boundary");
  CHECK(so::checklist_item_id("layer-check") == "layers");
  CHECK(so::checklist_item_id("seal-ring-present") == "seal-ring");
  CHECK(so::checklist_item_id("fillers-included") == "fill");
  CHECK(so::checklist_item_id("analog-pin-check") == "analog-pin-check");
}

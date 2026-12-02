// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The interim checklist profile: the generic profiles, the JSON reader with
// the program-profile field names, one test per validation error, the
// reserved -rd names and the 4 MiB cap (spec "Checklist profiles",
// "KLayout deck invocation and report import", "Sign-off input safety and
// limits"; design D4, Q-TAPEOUT-61, -63, -65).
//
// Owner: MODEL.

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/run/order.hpp"

namespace so = hefesto::tapeout::signoff;

namespace {

constexpr const char* kProfiles = "[cap:tapeout-signoff-checklist][req:Checklist profiles]";
constexpr const char* kKlayout = "[cap:tapeout-signoff-checklist][req:KLayout deck invocation and report import]";
constexpr const char* kLimits = "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]";

std::string code_of(const hefesto::diag::Outcome<so::ChecklistProfile>& outcome) {
  return outcome.ok() ? std::string{} : outcome.error().code;
}

std::string with_checks(std::string_view checks) {
  return R"({"id": "p", "version": 3, "pdk": {"family": "sky130"}, "checks": [)" + std::string{checks} + "]}";
}

hefesto::gds::MemorySource source_of(std::string_view text) {
  std::vector<std::byte> bytes(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    bytes[i] = static_cast<std::byte>(text[i]);
  }
  return hefesto::gds::MemorySource{std::move(bytes)};
}

const so::ItemSpec* find(const so::ChecklistProfile& profile, std::string_view id) {
  for (const auto& spec : profile.checks) {
    if (spec.id == id) {
      return &spec;
    }
  }
  return nullptr;
}

}  // namespace

TEST_CASE("each generic profile loads with the spec's shape", kProfiles) {
  CHECK(so::generic_profile_ids() ==
        std::vector<std::string>{"generic-gf180mcu", "generic-ihp-sg13g2", "generic-sky130"});
  for (const std::string family : {"sky130", "gf180mcu", "ihp-sg13g2"}) {
    INFO(family);
    const auto profile = so::generic_profile(family);
    REQUIRE(profile.has_value());
    CHECK(profile->id == "generic-" + family);
    CHECK(profile->version == 1);
    CHECK(profile->pdk.family == family);
    CHECK(profile->slots.empty());
    CHECK_FALSE(profile->top.literal.has_value());
    CHECK_FALSE(profile->top.pattern.has_value());
    CHECK_FALSE(profile->requirements.seal_ring);
    CHECK_FALSE(profile->requirements.fill);
    CHECK(profile->manufacturing_grid_nm == 5);
    CHECK(so::validate(*profile).ok());
    std::size_t decks = 0;
    for (const auto& spec : profile->checks) {
      INFO(spec.id);
      CHECK(spec.waivable);  // every item waivable
      if (spec.deck) {
        ++decks;
        CHECK(spec.severity == so::Severity::blocking);  // the decks gate
        CHECK_FALSE(spec.deck->deck_path.empty());
      }
    }
    CHECK(decks >= 2);
    const so::ItemSpec* lvs = find(*profile, "lvs");
    REQUIRE(lvs != nullptr);
    CHECK(lvs->severity == so::Severity::blocking);
    // The default order: the profile keeps every non-optional item in place.
    const auto order = so::run_order(*profile);
    REQUIRE(order.size() >= 8);
    CHECK(order[0].id == "top-cell");
    CHECK(order[7].id == "off-grid");
  }
  CHECK(find(*so::generic_profile("sky130"), "magic-drc")->severity == so::Severity::blocking);
  CHECK(find(*so::generic_profile("sky130"), "antenna")->severity == so::Severity::blocking);
}

TEST_CASE("No program selected: generic-gf180mcu has Magic DRC as a warning and a gating KLayout item", kProfiles) {
  const auto profile = so::generic_profile("gf180mcu");
  REQUIRE(profile.has_value());
  CHECK(find(*profile, "magic-drc")->severity == so::Severity::warning);
  CHECK(find(*profile, "antenna")->severity == so::Severity::warning);  // advisory Magic antenna
  const so::ItemSpec* drc = find(*profile, "klayout:gf180mcu-drc");
  REQUIRE(drc != nullptr);
  CHECK(drc->severity == so::Severity::blocking);
  CHECK(drc->deck->deck_path == "libs.tech/klayout/drc/gf180mcu.drc");
  CHECK(find(*profile, "klayout:gf180mcu-antenna")->severity == so::Severity::blocking);
  CHECK(find(*so::generic_profile("ihp-sg13g2"), "magic-drc")->severity == so::Severity::warning);
}

TEST_CASE("an unknown family has no generic profile", kProfiles) {
  CHECK_FALSE(so::generic_profile("scmos").has_value());
  CHECK_FALSE(so::generic_profile("").has_value());
}

TEST_CASE("a profile is read with the program-profile field names", kProfiles) {
  const auto profile = so::parse_profile(R"({
    "id": "tinytapeout-sky130A", "version": 7, "title": "TT", "url": "https://example.invalid",
    "pdk": {"family": "sky130", "variants": ["sky130A"], "version_hash": "abc"},
    "slots": [{"name": "1x1", "width_um": 161.0, "height_um": 111.52}],
    "top": {"pattern": "tt_um_*", "equals_file_stem": true},
    "layers": {"valid": ["68/20"], "forbidden": ["met5.*"], "boundary": "prBoundary.boundary",
               "pin_layers": ["met4.pin"], "power_pins": ["VGND", "VDPWR"]},
    "requires": {"seal_ring": false, "fill": false, "lvs": false, "origin_zero": true, "dbu_0_001": true,
                 "fill_cell": "*_fill"},
    "checks": [
      {"id": "top-cell", "program_name": "top_cell", "waivable": false},
      {"id": "klayout:feol", "deck": "libs.tech/klayout/drc/sky130A_mr.drc",
       "variables": {"zeta": "1", "feol": "true", "alpha": "x"}, "informational": ["cat.info"]}
    ],
    "manufacturing_grid_nm": 5,
    "seal_ring": {"marker_layer": "167/5", "cells": ["my_seal"]},
    "pin_template": "def/tt_block_1x1_pg.def",
    "cell_names": {"max_length": 32, "prefix": "top"},
    "package": [], "notes": "unknown keys are ignored"
  })");
  REQUIRE(profile.ok());
  const so::ChecklistProfile& p = profile.value();
  CHECK(p.id == "tinytapeout-sky130A");
  CHECK(p.version == 7);
  CHECK(p.pdk.variants == std::vector<std::string>{"sky130A"});
  CHECK(p.pdk.version_hash == "abc");
  REQUIRE(p.slots.size() == 1);
  CHECK(p.slots[0].width_um == 161.0);
  CHECK(p.top.pattern == "tt_um_*");
  CHECK(p.top.equals_file_stem);
  CHECK(p.layers.boundary == "prBoundary.boundary");
  CHECK(p.layers.power_pins == std::vector<std::string>{"VGND", "VDPWR"});
  CHECK(p.requirements.origin_zero);
  CHECK(p.requirements.fill_cell == "*_fill");
  REQUIRE(p.checks.size() == 2);
  CHECK(p.checks[0].title == "GDS readable and single top cell");  // default title
  CHECK(p.checks[0].category == so::Category::structure);
  CHECK_FALSE(p.checks[0].waivable);
  REQUIRE(p.checks[1].deck.has_value());
  // The -rd variables keep the file order (they are passed in that order).
  const std::vector<std::pair<std::string, std::string>> variables{{"zeta", "1"}, {"feol", "true"}, {"alpha", "x"}};
  CHECK(p.checks[1].deck->variables == variables);
  CHECK(p.checks[1].deck->informational == std::vector<std::string>{"cat.info"});
  CHECK(p.checks[1].category == so::Category::drc);
  CHECK(p.manufacturing_grid_nm == 5);
  REQUIRE(p.seal_ring.has_value());
  CHECK(p.seal_ring->marker_layer == so::LayerPair{167, 5});
  CHECK(p.pin_template == "def/tt_block_1x1_pg.def");
  REQUIRE(p.cell_names.has_value());
  CHECK(p.cell_names->max_length == 32U);
  CHECK(p.cell_names->prefix == "top");
}

TEST_CASE("the optional profile fields default to the built-in values", kProfiles) {
  const auto profile = so::parse_profile(R"({"id": "p", "version": 0, "pdk": {"family": "gf180mcu"}})");
  REQUIRE(profile.ok());
  CHECK_FALSE(profile.value().manufacturing_grid_nm.has_value());
  CHECK_FALSE(profile.value().seal_ring.has_value());
  CHECK_FALSE(profile.value().pin_template.has_value());
  CHECK_FALSE(profile.value().cell_names.has_value());
  CHECK(profile.value().checks.empty());
  CHECK(so::run_order(profile.value()).size() == so::default_checks().size());
}

TEST_CASE("Reserved variable in a profile", kKlayout) {
  for (const std::string name : {"input", "report", "topcell"}) {
    INFO(name);
    const auto profile = so::parse_profile(
        with_checks(R"({"id": "klayout:drc", "deck": "d.drc", "variables": {")" + name + R"(": "other.gds"}})"));
    REQUIRE_FALSE(profile.ok());
    CHECK(profile.error().code == "TAPEOUT-SIGNOFF-005");
    CHECK(profile.error().text.find("reserved -rd variable " + name) != std::string::npos);
  }
  so::ChecklistProfile built;
  built.id = "p";
  built.pdk.family = "sky130";
  built.checks.push_back(so::ItemSpec{});
  built.checks[0].id = "klayout:x";
  built.checks[0].deck = so::DeckSpec{"x.drc", {{"input", "a.gds"}}, {}};
  const auto status = so::validate(built);
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "TAPEOUT-SIGNOFF-005");
}

TEST_CASE("the Q-TAPEOUT-61 rules for -rd variable names and values", kKlayout) {
  CHECK(so::is_valid_variable_name("feol"));
  CHECK(so::is_valid_variable_name("_x9"));
  CHECK_FALSE(so::is_valid_variable_name(""));
  CHECK_FALSE(so::is_valid_variable_name("9x"));
  CHECK_FALSE(so::is_valid_variable_name("a-b"));
  CHECK(so::is_valid_variable_value("a b;c"));
  CHECK_FALSE(so::is_valid_variable_value("a\nb"));
  CHECK_FALSE(so::is_valid_variable_value("a\rb"));
  CHECK_FALSE(so::is_valid_variable_value(std::string_view{"a\0b", 3}));
}

TEST_CASE("each profile validation error has its code", kProfiles) {
  struct Case {
    std::string_view what;
    std::string json;
    std::string_view code;
  };
  const std::vector<Case> cases = {
      {"not JSON", "{", "TAPEOUT-SIGNOFF-003"},
      {"too deep", std::string(65, '[') + std::string(65, ']'), "TAPEOUT-SIGNOFF-003"},
      {"root not an object", "[]", "TAPEOUT-SIGNOFF-004"},
      {"missing id", R"({"version": 1, "pdk": {"family": "sky130"}})", "TAPEOUT-SIGNOFF-004"},
      {"empty id", R"({"id": "", "version": 1, "pdk": {"family": "sky130"}})", "TAPEOUT-SIGNOFF-004"},
      {"missing version", R"({"id": "p", "pdk": {"family": "sky130"}})", "TAPEOUT-SIGNOFF-004"},
      {"negative version", R"({"id": "p", "version": -1, "pdk": {"family": "sky130"}})", "TAPEOUT-SIGNOFF-004"},
      {"missing pdk", R"({"id": "p", "version": 1})", "TAPEOUT-SIGNOFF-004"},
      {"empty family", R"({"id": "p", "version": 1, "pdk": {"family": ""}})", "TAPEOUT-SIGNOFF-004"},
      {"variants not strings", R"({"id": "p", "version": 1, "pdk": {"family": "x", "variants": [1]}})",
       "TAPEOUT-SIGNOFF-004"},
      {"slots not an array", R"({"id": "p", "version": 1, "pdk": {"family": "x"}, "slots": {}})",
       "TAPEOUT-SIGNOFF-004"},
      {"slot without name", R"({"id": "p", "version": 1, "pdk": {"family": "x"}, "slots": [{"width_um": 1}]})",
       "TAPEOUT-SIGNOFF-004"},
      {"negative slot size",
       R"({"id": "p", "version": 1, "pdk": {"family": "x"}, "slots": [{"name": "a", "width_um": -1}]})",
       "TAPEOUT-SIGNOFF-004"},
      {"two top rules", R"({"id": "p", "version": 1, "pdk": {"family": "x"}, "top": {"literal": "a", "pattern": "b"}})",
       "TAPEOUT-SIGNOFF-004"},
      {"requires flag not bool", R"({"id": "p", "version": 1, "pdk": {"family": "x"}, "requires": {"fill": 1}})",
       "TAPEOUT-SIGNOFF-004"},
      {"checks not an array", R"({"id": "p", "version": 1, "pdk": {"family": "x"}, "checks": {}})",
       "TAPEOUT-SIGNOFF-004"},
      {"check without id", with_checks(R"({"title": "x"})"), "TAPEOUT-SIGNOFF-004"},
      {"unknown severity", with_checks(R"({"id": "boundary", "severity": "fatal"})"), "TAPEOUT-SIGNOFF-004"},
      {"unknown category", with_checks(R"({"id": "boundary", "category": "misc"})"), "TAPEOUT-SIGNOFF-004"},
      {"waivable not bool", with_checks(R"({"id": "boundary", "waivable": "yes"})"), "TAPEOUT-SIGNOFF-004"},
      {"variables not an object", with_checks(R"({"id": "klayout:a", "deck": "a", "variables": []})"),
       "TAPEOUT-SIGNOFF-004"},
      {"variable value not a string", with_checks(R"({"id": "klayout:a", "deck": "a", "variables": {"x": 1}})"),
       "TAPEOUT-SIGNOFF-004"},
      {"bad marker layer", R"({"id": "p", "version": 1, "pdk": {"family": "x"}, "seal_ring": {"marker_layer": "167"}})",
       "TAPEOUT-SIGNOFF-004"},
      {"grid not a whole number", R"({"id": "p", "version": 1, "pdk": {"family": "x"}, "manufacturing_grid_nm": 2.5})",
       "TAPEOUT-SIGNOFF-004"},
      {"max_length too large",
       R"({"id": "p", "version": 1, "pdk": {"family": "x"}, "cell_names": {"max_length": 70000}})",
       "TAPEOUT-SIGNOFF-004"},
      {"invalid variable name", with_checks(R"({"id": "klayout:a", "deck": "a", "variables": {"a-b": "1"}})"),
       "TAPEOUT-SIGNOFF-006"},
      {"line break in a value", with_checks(R"({"id": "klayout:a", "deck": "a", "variables": {"a": "1\n2"}})"),
       "TAPEOUT-SIGNOFF-006"},
      {"duplicate check id", with_checks(R"({"id": "boundary"}, {"id": "boundary"})"), "TAPEOUT-SIGNOFF-007"},
      {"deck item without deck", with_checks(R"({"id": "klayout:a"})"), "TAPEOUT-SIGNOFF-007"},
  };
  for (const auto& c : cases) {
    INFO(c.what);
    CHECK(code_of(so::parse_profile(c.json)) == c.code);
  }
}

TEST_CASE("Deeply nested profile", kLimits) {
  // Q-TAPEOUT-91: depth 64 is accepted by the depth check, 65 is refused before parsing.
  const std::string at_cap = std::string(64, '[') + std::string(64, ']');
  CHECK(code_of(so::parse_profile(at_cap)) == "TAPEOUT-SIGNOFF-004");  // valid JSON, not an object
  const std::string past = std::string(65, '[') + std::string(65, ']');
  CHECK(code_of(so::parse_profile(past)) == "TAPEOUT-SIGNOFF-003");
}

TEST_CASE("the profile cap is 4 MiB, at and one past the cap, in both modes", kLimits) {
  // The readers take no compat setting: the result is pinned in both modes.
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    hefesto::compat::CompatSettings compat;
    compat.magic_compat = magic_compat;
    const std::size_t cap = so::ProfileLimits{}.max_bytes;
    REQUIRE(cap == std::size_t{4} << 20U);
    std::string at_cap = R"({"id": "p", "version": 1, "pdk": {"family": "sky130"}})";
    at_cap.resize(cap, ' ');
    auto at = source_of(at_cap);
    CHECK(so::load_profile(at).ok());
    CHECK(so::parse_profile(at_cap).ok());
    std::string past = at_cap + " ";
    auto over = source_of(past);
    CHECK(code_of(so::load_profile(over)) == "TAPEOUT-SIGNOFF-002");
    CHECK(code_of(so::parse_profile(past)) == "TAPEOUT-SIGNOFF-002");
  }
}

TEST_CASE("A slot without a size", kProfiles) {
  // Regression: a fixed slot with no width_um or height_um read as 0 x 0, so
  // every design failed with "Shapes outside project area".
  const auto profile_with = [](std::string_view slot) {
    return R"({"id": "p", "version": 1, "pdk": {"family": "sky130"}, "slots": [)" + std::string{slot} + "]}";
  };
  CHECK(code_of(so::parse_profile(profile_with(R"({"name": "1x1"})"))) == "TAPEOUT-SIGNOFF-004");
  CHECK(code_of(so::parse_profile(profile_with(R"({"name": "1x1", "width_um": 161.0})"))) == "TAPEOUT-SIGNOFF-004");
  CHECK(code_of(so::parse_profile(profile_with(R"({"name": "1x1", "width_um": 0, "height_um": 111.52})"))) ==
        "TAPEOUT-SIGNOFF-004");
  CHECK(so::parse_profile(profile_with(R"({"name": "1x1", "width_um": 161.0, "height_um": 111.52})")).ok());
  CHECK(so::parse_profile(profile_with(R"({"name": "2x2", "generator": "waferspace"})")).ok());
}

TEST_CASE("Unknown check id", kProfiles) {
  // Q-TAPEOUT-94: a typo such as "top_cell" used to become a blocking item
  // with no evaluator, `not-run` for ever, so the run was never ready.
  CHECK(code_of(so::parse_profile(with_checks(R"({"id": "top_cell"})"))) == "TAPEOUT-SIGNOFF-007");
  const auto refused = so::parse_profile(with_checks(R"({"id": "top_cell"})"));
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().text.find("checks[0].id: unknown check id \"top_cell\"") != std::string::npos);
  CHECK(so::parse_profile(with_checks(R"({"id": "precheck_pdn", "program_name": "pdn"})")).ok());
  CHECK(so::parse_profile(with_checks(R"({"id": "platform-review", "external": "https://example.org/check"})")).ok());
  CHECK(so::parse_profile(with_checks(R"({"id": "klayout:extra", "deck": "x.drc"})")).ok());
  CHECK(so::parse_profile(with_checks(R"({"id": "em-ir"})")).ok());
}

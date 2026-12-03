// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tapeout-shuttle-packages: the program profile reader, its schema and the
// profile input limits of Q-TAPEOUT-24 (each limit run in both magic-compat
// modes with the same result).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "hefesto/tapeout/shuttle/profile/codes.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "profile_test_support.hpp"

namespace shuttle = hefesto::tapeout::shuttle;
namespace codes = hefesto::tapeout::shuttle::profile_codes;
using shuttle::test::in_both_modes;
using shuttle::test::minimal_profile;

namespace {

std::string nested_arrays(std::size_t depth) {
  return std::string(depth, '[') + std::string(depth, ']');
}

std::string array_of(std::size_t items) {
  std::string out = "[";
  for (std::size_t i = 0; i < items; ++i) {
    out += i == 0 ? "0" : ",0";
  }
  return out + "]";
}

/// The code of a refused read, or "accepted".
std::string outcome_code(const std::string& json) {
  const auto profile = shuttle::read_profile(json);
  return profile ? std::string{"accepted"} : profile.error().code;
}

bool has_extra(const shuttle::ProgramProfile& profile, const std::string& path) {
  return std::any_of(profile.extra.begin(), profile.extra.end(),
                     [&](const shuttle::UnknownMember& m) { return m.path == path; });
}

}  // namespace

TEST_CASE("a minimal profile reads into the model", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const auto profile = shuttle::read_profile(minimal_profile());
  REQUIRE(profile);
  CHECK(profile.value().id == "test-minimal");
  CHECK(profile.value().version == 1);
  CHECK(profile.value().pdk.family == "sky130");
  CHECK(profile.value().pdk.variants == std::vector<std::string>{"sky130A"});
  CHECK(profile.value().top.kind == shuttle::TopRule::Kind::literal);
  CHECK(profile.value().top.literals == std::vector<std::string>{"chip_top"});
  REQUIRE(profile.value().package.size() == 1);
  CHECK(profile.value().package[0].generator == shuttle::Generator::gds);
  CHECK(profile.value().package[0].required);
  CHECK(profile.value().extra.empty());
}

TEST_CASE("every member of the profile format is read", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const auto profile = shuttle::read_profile(R"({
    "id": "full", "version": 3, "title": "Full", "url": "https://example.org/", "aliases": ["old-full"],
    "pdk": {"family": "gf180mcu", "variants": ["gf180mcuD"], "version": "abc", "min_version": "def"},
    "slots": [{"name": "1x1", "width_um": 10.5, "height_um": 20.25, "template_def": "t.def"},
              {"name": "gen", "generator": "tt-tiles"}],
    "top": {"pattern": "tt_um_*", "equals_file_stem": true},
    "layers": {"valid": ["met1.drawing", [68, 20], {"name": "met2", "layer": 69, "datatype": 20}],
               "forbidden": ["met5.drawing"], "boundary": "prBoundary.boundary",
               "pin_layers": [{"name": "met4.pin", "layer": 71, "datatype": 16}],
               "power_pins": [{"name": "VGND", "use": "ground"}, {"name": "VAPWR", "use": "power", "optional": true}]},
    "requires": {"seal_ring": true, "fill": true, "lvs": true, "origin_zero": true, "dbu_0_001": true,
                 "seal_ring_cell": ["*seal*"], "fill_cell": ["*FILL*"], "identification_cells": ["id"],
                 "identification_option": "cob"},
    "checks": [{"id": "drc", "program_name": "KLayout DRC", "severity": "warning", "waivable": true,
                "klayout": {"deck": "d.drc", "variables": [{"name": "feol", "value": "true"}]}},
               {"id": "lic", "program_name": "License", "external": "https://example.org/precheck",
                "pdk_variants": ["gf180mcuD"]}],
    "package": [{"path": "info.yaml", "generator": "metadata"}, {"path": "g/{top}.gds.gz", "generator": "gds.gz"},
                {"path": "src/project.v", "generator": "verilog-blackbox", "required": false},
                {"path": "docs/info.md", "generator": "copy", "source": "docs/info.md"}],
    "metadata_schema": {"kind": "tinytapeout-info-yaml", "path": "info.yaml", "schema_version": "6"},
    "template_marker": {"paths": ["info.yaml"], "template_url": "https://example.org/template"},
    "external_steps": ["push"],
    "verification": {"sources": [{"url": "https://example.org/r", "commit": "0123", "date_read": "2026-12-02"}],
                     "unverified": [{"fact": "area", "check_against": "https://example.org/"}],
                     "last_confirmed": "2026-12-02"},
    "notes": "deadline"})");
  REQUIRE(profile);
  const shuttle::ProgramProfile& p = profile.value();
  CHECK(p.aliases == std::vector<std::string>{"old-full"});
  CHECK(p.pdk.required_version == "abc");
  CHECK(p.pdk.minimum_version == "def");
  REQUIRE(p.slots.size() == 2);
  CHECK(p.slots[0].width_um == 10.5);
  CHECK(p.slots[0].template_def == "t.def");
  CHECK(p.slots[1].generator == "tt-tiles");
  CHECK_FALSE(p.slots[1].width_um.has_value());
  CHECK(p.top.kind == shuttle::TopRule::Kind::pattern);
  CHECK(p.top.equals_file_stem);
  REQUIRE(p.layers.valid.size() == 3);
  CHECK(p.layers.valid[0].name == "met1.drawing");
  CHECK(p.layers.valid[1].layer == 68);
  CHECK(p.layers.valid[1].datatype == 20);
  CHECK(p.layers.valid[2].name == "met2");
  CHECK(p.layers.power_pins[0].use == shuttle::PinUse::ground);
  CHECK(p.layers.power_pins[1].optional);
  CHECK(p.requirements.seal_ring);
  CHECK(p.requirements.identification_option == "cob");
  REQUIRE(p.checks.size() == 2);
  CHECK(p.checks[0].severity == shuttle::CheckSeverity::warning);
  REQUIRE(p.checks[0].klayout.has_value());
  CHECK(p.checks[0].klayout->variables[0].name == "feol");
  CHECK(p.checks[1].external == "https://example.org/precheck");
  CHECK(p.checks[1].pdk_variants == std::vector<std::string>{"gf180mcuD"});
  REQUIRE(p.package.size() == 4);
  CHECK(p.package[1].generator == shuttle::Generator::gds_gz);
  CHECK(shuttle::generator_name(p.package[2].generator) == "verilog-blackbox");
  CHECK_FALSE(p.package[2].required);
  CHECK(p.package[3].source == "docs/info.md");
  REQUIRE(p.metadata.has_value());
  CHECK(p.metadata->kind == shuttle::MetadataKind::tinytapeout_info_yaml);
  CHECK(p.template_marker.paths == std::vector<std::string>{"info.yaml"});
  CHECK(p.verification.unverified[0].fact == "area");
  CHECK(p.notes == "deadline");
  CHECK(p.extra.empty());
}

TEST_CASE("unknown members are kept with their JSON pointer and ignored",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const auto profile = shuttle::read_profile(
      R"({"id": "u", "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A"], "x/y": 1},
          "top": {"literal": ["a", "b"]}, "future": {"k": [1, 2]},
          "checks": [{"id": "c", "program_name": "C", "option": "cob"}]})");
  REQUIRE(profile);
  CHECK(has_extra(profile.value(), "/future"));
  CHECK(has_extra(profile.value(), "/pdk/x~1y"));
  CHECK(has_extra(profile.value(), "/checks/0/option"));
  const auto future = std::find_if(profile.value().extra.begin(), profile.value().extra.end(),
                                   [](const auto& m) { return m.path == "/future"; });
  CHECK(future->json == R"({"k":[1,2]})");
  CHECK(profile.value().top.literals == std::vector<std::string>{"a", "b"});
}

TEST_CASE("schema errors name the member", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  struct Case {
    const char* json;
    std::string_view code;
    const char* member;
  };
  const Case cases[] = {
      {R"({"version": 1, "pdk": {"family": "sky130"}, "top": {"literal": "a"}})", codes::kSchema, "/id"},
      {R"({"id": "x", "pdk": {"family": "sky130"}, "top": {"literal": "a"}})", codes::kSchema, "/version"},
      {R"({"id": "x", "version": 0, "pdk": {"family": "sky130"}, "top": {"literal": "a"}})", codes::kSchema,
       "/version"},
      {R"({"id": "x", "version": -2, "pdk": {"family": "sky130"}, "top": {"literal": "a"}})", codes::kSchema,
       "/version"},
      {R"({"id": "x", "version": 1, "top": {"literal": "a"}})", codes::kSchema, "/pdk"},
      {R"({"id": "x", "version": 1, "pdk": {"family": "sky130"}})", codes::kTopRule, "/top"},
      {R"({"id": "x", "version": 1, "pdk": {"family": "sky130"}, "top": {"literal": "a", "pattern": "b"}})",
       codes::kTopRule, "/top"},
      {R"({"id": "x", "version": 1, "pdk": {"family": "sky130"}, "top": {}})", codes::kTopRule, "/top"},
      {R"({"id": "x", "version": 1, "pdk": {"family": 4}, "top": {"literal": "a"}})", codes::kSchema,
       "/pdk/family"},
      {R"({"id": "x", "version": 1, "pdk": {"family": "s"}, "top": {"literal": "a"},
           "package": [{"path": "a", "generator": "zip"}]})",
       codes::kSchema, "/package/0/generator"},
      {R"({"id": "x", "version": 1, "pdk": {"family": "s"}, "top": {"literal": "a"},
           "checks": [{"id": "c", "program_name": "C", "severity": "fatal"}]})",
       codes::kSchema, "/checks/0/severity"},
      {R"({"id": "x", "version": 1, "pdk": {"family": "s"}, "top": {"literal": "a"},
           "layers": {"power_pins": [{"name": "V", "use": "signal"}]}})",
       codes::kSchema, "/layers/power_pins/0/use"},
      {R"({"id": "x", "version": 1, "pdk": {"family": "s"}, "top": {"literal": "a"},
           "layers": {"valid": [[1, 2, 3]]}})",
       codes::kSchema, "/layers/valid/0"},
      {R"({"id": "x", "version": 1, "pdk": {"family": "s"}, "top": {"literal": "a"},
           "metadata_schema": {"kind": "toml", "path": "a.toml"}})",
       codes::kSchema, "/metadata_schema/kind"},
      {R"([1, 2])", codes::kSchema, "/"},
  };
  for (const Case& c : cases) {
    INFO(c.json);
    const auto profile = shuttle::read_profile(c.json);
    REQUIRE_FALSE(profile);
    CHECK(profile.error().code == c.code);
    CHECK(profile.error().text.find(std::string{"member "} + c.member + ":") != std::string::npos);
  }
}

TEST_CASE("a profile that is not JSON is refused", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  for (const char* text : {"", "{", "{\"id\": }", "{} {}", "nul"}) {
    INFO(text);
    const auto profile = shuttle::read_profile(text);
    REQUIRE_FALSE(profile);
    CHECK(profile.error().code == codes::kSyntax);
  }
}

TEST_CASE("profile size limit: 1 MiB, checked before parsing, in both modes",
          "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const std::size_t limit = std::size_t{1} << 20U;
  // Exactly 1 MiB is accepted: the profile padded with trailing whitespace.
  std::string at_limit = minimal_profile();
  at_limit += std::string(limit - at_limit.size(), ' ');
  std::string over = at_limit + " ";
  in_both_modes([&](const auto& /*settings*/) {
    CHECK(outcome_code(at_limit) == "accepted");
    const auto refused = shuttle::read_profile(over);
    REQUIRE_FALSE(refused);
    CHECK(refused.error().code == codes::kSizeLimit);
    CHECK(refused.error().text.find("profile size limit") != std::string::npos);
    // Checked before parsing: invalid JSON over the limit still reports the size.
    CHECK(outcome_code(std::string(limit + 1, '{')) == std::string{codes::kSizeLimit});
  });
}

TEST_CASE("profile depth limit: 32 levels, in both modes", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  // The root object is level 1, so a member can hold 31 nested arrays.
  const std::string at_limit = minimal_profile(R"("deep": )" + nested_arrays(31));
  const std::string over = minimal_profile(R"("deep": )" + nested_arrays(32));
  in_both_modes([&](const auto& /*settings*/) {
    CHECK(outcome_code(at_limit) == "accepted");
    const auto refused = shuttle::read_profile(over);
    REQUIRE_FALSE(refused);
    CHECK(refused.error().code == codes::kDepthLimit);
    CHECK(refused.error().text.find("profile depth limit") != std::string::npos);
    // Far deeper input stops at the limit too (never built, no recursion).
    CHECK(outcome_code(nested_arrays(100000)) == std::string{codes::kDepthLimit});
  });
}

TEST_CASE("profile array limit: 4096 items, in both modes", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const std::string at_limit = minimal_profile(R"("big": )" + array_of(4096));
  const std::string over = minimal_profile(R"("big": )" + array_of(4097));
  in_both_modes([&](const auto& /*settings*/) {
    CHECK(outcome_code(at_limit) == "accepted");
    const auto refused = shuttle::read_profile(over);
    REQUIRE_FALSE(refused);
    CHECK(refused.error().code == codes::kArrayLimit);
    CHECK(refused.error().text.find("profile array limit") != std::string::npos);
  });
}

TEST_CASE("profile string limit: 4096 bytes for values and member names, in both modes",
          "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const std::string at_limit = minimal_profile(R"("notes": ")" + std::string(4096, 'n') + "\"");
  const std::string over_value = minimal_profile(R"("notes": ")" + std::string(4097, 'n') + "\"");
  const std::string over_key = minimal_profile("\"" + std::string(4097, 'k') + "\": 1");
  in_both_modes([&](const auto& /*settings*/) {
    CHECK(outcome_code(at_limit) == "accepted");
    for (const std::string* text : {&over_value, &over_key}) {
      const auto refused = shuttle::read_profile(*text);
      REQUIRE_FALSE(refused);
      CHECK(refused.error().code == codes::kStringLimit);
      CHECK(refused.error().text.find("profile string limit") != std::string::npos);
    }
  });
}

TEST_CASE("profile limits can be lowered by the caller", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  shuttle::ProfileLimits limits;
  limits.max_array_items = 1;
  const auto refused = shuttle::read_profile(minimal_profile(R"("aliases": ["a", "b"])"), limits);
  REQUIRE_FALSE(refused);
  CHECK(refused.error().code == codes::kArrayLimit);
}

// Regression (round-1 review): nlohmann's DOM builder kept the last of two
// equal keys, so {"version": 1, "version": 9} loaded as version 9.
TEST_CASE("Repeated key in a profile: refused, in both modes",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const std::string top_level = minimal_profile(R"("version": 9)");
  const std::string nested = minimal_profile(R"("requires": {"fill": true, "fill": false})");
  const std::string in_array = minimal_profile(R"("slots": [{"name": "a", "name": "b"}])");
  in_both_modes([&](const auto& /*settings*/) {
    for (const std::string* text : {&top_level, &nested, &in_array}) {
      const auto refused = shuttle::read_profile(*text);
      REQUIRE_FALSE(refused);
      CHECK(refused.error().code == codes::kDuplicate);
    }
    CHECK(shuttle::read_profile(top_level).error().text ==
          "profile key \"version\" appears more than once in one object");
    // The same key in sibling objects is not a repeat.
    CHECK(outcome_code(minimal_profile(R"("slots": [{"name": "a"}, {"name": "b"}])")) == "accepted");
  });
}

TEST_CASE("a top rule may name a default", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const auto pattern = shuttle::read_profile(
      R"({"id": "x", "version": 1, "pdk": {"family": "gf180mcu", "variants": ["gf180mcuD"]},
          "top": {"pattern": "*", "equals_file_stem": true, "default": "chip_top"}})");
  REQUIRE(pattern);
  CHECK(pattern.value().top.default_name == "chip_top");
  CHECK(pattern.value().extra.empty());
  CHECK(outcome_code(
            R"({"id": "x", "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A"]},
                        "top": {"pattern": "*", "default": 3}})") == std::string{codes::kSchema});
}

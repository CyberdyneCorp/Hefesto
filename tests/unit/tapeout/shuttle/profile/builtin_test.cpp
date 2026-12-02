// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tapeout-shuttle-packages: the seven built-in program profiles (design D5)
// and their verification records (Q-TAPEOUT-15, -18, -19, -20, -21).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/registry.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"
#include "hefesto/tapeout/shuttle/profile/validate.hpp"
#include "profile_test_support.hpp"

namespace shuttle = hefesto::tapeout::shuttle;
using shuttle::test::builtin;

namespace {

const std::vector<std::string> kBuiltinIds{
    "chipfoundry-caravel",        "ihp-openmpw",        "tinytapeout-gf180mcuD", "tinytapeout-ihp-sg13cmos5l",
    "tinytapeout-ihp-sg13g2",     "tinytapeout-sky130A", "waferspace-gf180mcu"};

std::vector<std::string> program_names(const shuttle::ProgramProfile& profile) {
  std::vector<std::string> out;
  for (const auto& check : profile.checks) {
    out.push_back(check.program_name);
  }
  return out;
}

const shuttle::CheckItem* check(const shuttle::ProgramProfile& profile, std::string_view program_name) {
  const auto it = std::find_if(profile.checks.begin(), profile.checks.end(),
                               [&](const auto& c) { return c.program_name == program_name; });
  return it == profile.checks.end() ? nullptr : &*it;
}

bool has(const std::vector<std::string>& list, std::string_view name) {
  return std::find(list.begin(), list.end(), name) != list.end();
}

}  // namespace

TEST_CASE("the seven built-in profiles are embedded, read and valid",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const shuttle::BuiltinProfileSource source;
  CHECK(source.diagnostics().empty());
  std::vector<std::string> ids;
  for (const auto& ref : source.list()) {
    ids.push_back(ref.id);
    CHECK(ref.version == 1);
    CHECK(ref.origin == shuttle::ProfileOrigin::builtin);
  }
  CHECK(ids == kBuiltinIds);
  for (const std::string& id : kBuiltinIds) {
    INFO(id);
    const auto profile = shuttle::read_profile(shuttle::test::builtin_json(id));
    REQUIRE(profile);
    CHECK(shuttle::validate_profile(profile.value()));
  }
}

TEST_CASE("Tiny Tapeout tile size", "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const shuttle::ProgramProfile profile = builtin("tinytapeout-sky130A");
  const auto slot = std::find_if(profile.slots.begin(), profile.slots.end(), [](const auto& s) { return s.name == "1x1"; });
  REQUIRE(slot != profile.slots.end());
  CHECK(slot->width_um == 161.0);
  CHECK(slot->height_um == 111.52);
  CHECK(slot->template_def == "tech/sky130A/def/tt_block_1x1_pg.def");
  CHECK(profile.requirements.origin_zero);
  std::vector<std::string> forbidden;
  for (const auto& layer : profile.layers.forbidden) {
    forbidden.push_back(layer.name);
  }
  CHECK(forbidden == std::vector<std::string>{"met5.drawing", "met5.pin", "met5.label"});
  // Q-TAPEOUT-100: the tile table is tt-support-tools 9d13ff3e tech/sky130A/tile_sizes.yaml
  // (twelve sizes, TAPEOUT-SHUTTLE-02), not the seven of the template info.yaml comment.
  std::vector<std::string> tiles;
  for (const auto& s : profile.slots) {
    tiles.push_back(s.name);
  }
  CHECK(tiles == std::vector<std::string>{"1x1", "1x2", "2x2", "3x2", "4x2", "6x2", "8x2", "3x4", "4x4", "5x4",
                                          "6x4", "8x4"});
  const auto big = std::find_if(profile.slots.begin(), profile.slots.end(), [](const auto& s) { return s.name == "8x4"; });
  REQUIRE(big != profile.slots.end());
  CHECK(big->width_um == 1378.16);
  CHECK(big->height_um == 511.36);
  CHECK(big->template_def == "tech/sky130A/def/tt_block_8x4_pg.def");
}

TEST_CASE("Tiny Tapeout profiles: top rule, power pins and package",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  for (const char* id : {"tinytapeout-sky130A", "tinytapeout-gf180mcuD", "tinytapeout-ihp-sg13g2",
                         "tinytapeout-ihp-sg13cmos5l"}) {
    INFO(id);
    const shuttle::ProgramProfile profile = builtin(id);
    CHECK(profile.top.kind == shuttle::TopRule::Kind::pattern);
    CHECK(profile.top.pattern == "tt_um_*");
    CHECK(profile.top.equals_file_stem);
    std::vector<std::string> pins;
    for (const auto& pin : profile.layers.power_pins) {
      pins.push_back(pin.name);
    }
    CHECK(pins == std::vector<std::string>{"VGND", "VDPWR", "VAPWR"});
    std::vector<std::string> paths;
    for (const auto& entry : profile.package) {
      paths.push_back(entry.path);
    }
    CHECK(paths == std::vector<std::string>{"info.yaml", "gds/{top}.gds", "lef/{top}.lef", "src/project.v",
                                            "docs/info.md"});
    REQUIRE(profile.metadata.has_value());
    CHECK(profile.metadata->schema_version == "6");
    CHECK(profile.verification.sources.front().commit == "9d13ff3e3e6202090740110438c6a10c1d62ca0f");
  }
  CHECK(program_names(builtin("tinytapeout-sky130A")) ==
        std::vector<std::string>{"Magic DRC", "KLayout FEOL", "KLayout BEOL", "KLayout offgrid",
                                 "KLayout pin label overlapping drawing", "KLayout zero area", "KLayout Checks",
                                 "Pin check", "Boundary check", "Power pin check", "Layer check", "Cell name check",
                                 "urpm/nwell check", "Analog pin check", "Verilog syntax check"});
  CHECK(program_names(builtin("tinytapeout-ihp-sg13g2")) ==
        std::vector<std::string>{"KLayout pin label overlapping drawing", "KLayout SG13G2 DRC", "KLayout zero area",
                                 "KLayout Checks", "Pin check", "Boundary check", "Layer check", "Cell name check",
                                 "Analog pin check", "Verilog syntax check"});
  CHECK(builtin("tinytapeout-gf180mcuD").slots.front().width_um == 346.64);
  REQUIRE(check(builtin("tinytapeout-sky130A"), "Verilog syntax check") != nullptr);
  CHECK(check(builtin("tinytapeout-sky130A"), "Verilog syntax check")->external.has_value());
}

TEST_CASE("ChipFoundry Caravel: cf-precheck's 17 checks in order",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const shuttle::ProgramProfile profile = builtin("chipfoundry-caravel");
  CHECK(profile.aliases == std::vector<std::string>{"caravel-user-project"});
  CHECK(profile.pdk.variants == std::vector<std::string>{"sky130A"});
  CHECK(program_names(profile) ==
        std::vector<std::string>{"topcell_check", "gpio_defines", "pdn", "metal_check", "xor", "magic_drc",
                                 "klayout_feol", "klayout_beol", "klayout_offgrid",
                                 "klayout_metal_minimum_clear_area_density",
                                 "klayout_pin_label_purposes_overlapping_drawing", "klayout_zero_area", "spike_check",
                                 "illegal_cellname_check", "openram_sram_check", "oeb", "lvs"});
  CHECK(check(profile, "magic_drc")->severity == shuttle::CheckSeverity::warning);
  for (const char* name : {"gpio_defines", "pdn", "openram_sram_check"}) {
    INFO(name);
    CHECK(check(profile, name)->external == "https://github.com/chipfoundry/cf-precheck");
  }
  CHECK_FALSE(check(profile, "xor")->external.has_value());
  REQUIRE(profile.slots.size() == 1);
  CHECK(profile.slots[0].width_um == 2920.0);
  CHECK(profile.slots[0].height_um == 3520.0);
  CHECK(profile.top.pattern == "user_*project_wrapper");
}

TEST_CASE("wafer.space: seal ring and fill required in the layout, Run 3 slots",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const shuttle::ProgramProfile profile = builtin("waferspace-gf180mcu");
  CHECK(profile.requirements.seal_ring);
  CHECK(profile.requirements.fill);
  CHECK(profile.requirements.identification_option == "cob");
  CHECK(profile.requirements.identification_cells.size() == 4);
  std::vector<std::string> slots;
  for (const auto& s : profile.slots) {
    slots.push_back(s.name + " " + std::to_string(static_cast<int>(*s.width_um)) + "x" +
                    std::to_string(static_cast<int>(*s.height_um)));
  }
  CHECK(slots == std::vector<std::string>{"1x1 3932x5122", "0p5x1 1936x5122", "1x0p5 3932x2531", "0p5x0p5 1936x2531"});
  CHECK(profile.notes.find("16 December 2026") != std::string::npos);
  CHECK(check(profile, "Magic.DRC")->severity == shuttle::CheckSeverity::warning);
}

TEST_CASE("IHP Open-Silicon-MPW: fill, seal ring and LVS required",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const shuttle::ProgramProfile profile = builtin("ihp-openmpw");
  CHECK(profile.pdk.variants == std::vector<std::string>{"ihp-sg13g2"});
  CHECK(profile.requirements.seal_ring);
  CHECK(profile.requirements.fill);
  CHECK(profile.requirements.lvs);
  CHECK(profile.top.kind == shuttle::TopRule::Kind::from_field);
  CHECK(profile.top.from_field == "top_cell_name");
  REQUIRE(profile.metadata.has_value());
  CHECK(profile.metadata->kind == shuttle::MetadataKind::ihp_info_json);
  CHECK(profile.slots.empty());
  CHECK(has(profile.external_steps,
            "open an issue on IHP-GmbH/Open-Silicon-MPW requesting submodule inclusion of IHP__<abbrev><NNNN>"));
}

TEST_CASE("Unverified IHP area", "[cap:tapeout-shuttle-packages][req:Program sources and verification]") {
  const shuttle::ProgramProfile profile = builtin("ihp-openmpw");
  const auto& facts = profile.verification.unverified;
  const auto area =
      std::find_if(facts.begin(), facts.end(), [](const auto& f) { return f.fact == "die-area limit"; });
  REQUIRE(area != facts.end());
  CHECK(area->check_against == "https://github.com/IHP-GmbH/Open-Silicon-MPW");
  REQUIRE(profile.verification.sources.size() == 1);
  CHECK(profile.verification.sources[0].commit == "18b9e30fcc6d4cbb229099201ebb0ef562e82e42");
}

TEST_CASE("every built-in profile carries a verification record read on 2026-12-02",
          "[cap:tapeout-shuttle-packages][req:Program sources and verification]") {
  for (const std::string& id : kBuiltinIds) {
    INFO(id);
    const shuttle::ProgramProfile profile = builtin(id);
    CHECK(profile.verification.last_confirmed == "2026-12-02");
    REQUIRE_FALSE(profile.verification.sources.empty());
    for (const auto& source : profile.verification.sources) {
      CHECK(source.url.rfind("https://", 0) == 0);
      CHECK(source.date_read == "2026-12-02");
      const bool repository = source.url.find("github.com") != std::string::npos;
      CHECK(source.commit.size() == (repository ? 40U : 0U));
    }
    for (const auto& fact : profile.verification.unverified) {
      CHECK_FALSE(fact.fact.empty());
      CHECK(fact.check_against.rfind("https://", 0) == 0);
    }
  }
}

TEST_CASE("caravel-user-project is an alias of chipfoundry-caravel",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const shuttle::ProfileRegistry registry = shuttle::default_registry();
  const auto by_alias = registry.find("caravel-user-project");
  REQUIRE(by_alias);
  CHECK(by_alias.value().profile.id == "chipfoundry-caravel");
  CHECK(by_alias.value().ref.origin == shuttle::ProfileOrigin::builtin);
  CHECK(registry.diagnostics().empty());
}

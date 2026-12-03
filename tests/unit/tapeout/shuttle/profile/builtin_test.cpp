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

// Regression (round-1 review): the names came from cf-precheck's README
// (pdn, metal_check, klayout_metal_minimum_clear_area_density,
// klayout_zero_area, oeb before lvs); the program's results are keyed by the
// `__ref__` names of ALL_CHECKS (Q-TAPEOUT-104).
TEST_CASE("ChipFoundry names from the program code: cf-precheck's ALL_CHECKS in order",
          "[cap:tapeout-shuttle-packages][req:Reproduced program prechecks]") {
  const shuttle::ProgramProfile profile = builtin("chipfoundry-caravel");
  CHECK(profile.aliases == std::vector<std::string>{"caravel-user-project"});
  CHECK(profile.pdk.variants == std::vector<std::string>{"sky130A"});
  // cf-precheck @ fd84d3a6 src/cf_precheck/check_manager.py:47-65.
  CHECK(program_names(profile) ==
        std::vector<std::string>{"topcell_check", "gpio_defines", "pdnmulti", "metalcheck", "xor", "magic_drc",
                                 "klayout_feol", "klayout_beol", "klayout_offgrid", "klayout_met_min_ca_density",
                                 "klayout_pin_label_purposes_overlapping_drawing", "klayout_zeroarea", "spike_check",
                                 "illegal_cellname_check", "openram_sram_check", "lvs", "oeb"});
  CHECK(check(profile, "magic_drc")->severity == shuttle::CheckSeverity::warning);
  for (const char* name : {"gpio_defines", "pdnmulti", "openram_sram_check", "oeb"}) {
    INFO(name);
    CHECK(check(profile, name)->external == "https://github.com/chipfoundry/cf-precheck");
  }
  // pdnmulti is gf180mcuC/D only (pdn.py __supported_pdks__): it never applies
  // to this sky130A profile.
  CHECK(check(profile, "pdnmulti")->pdk_variants == std::vector<std::string>{"gf180mcuC", "gf180mcuD"});
  CHECK_FALSE(check(profile, "xor")->external.has_value());
  CHECK_FALSE(check(profile, "lvs")->external.has_value());
}

// Regression (round-1 review): the pattern user_*project_wrapper also
// accepted user_foo_project_wrapper; cf-precheck's topcell_check names two
// cells.
TEST_CASE("Caravel area: the top is one of the two wrapper names",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const shuttle::ProgramProfile profile = builtin("chipfoundry-caravel");
  REQUIRE(profile.slots.size() == 1);
  CHECK(profile.slots[0].width_um == 2920.0);
  CHECK(profile.slots[0].height_um == 3520.0);
  CHECK(profile.top.kind == shuttle::TopRule::Kind::literal);
  CHECK(profile.top.literals == std::vector<std::string>{"user_project_wrapper", "user_analog_project_wrapper"});
  CHECK(profile.top.equals_file_stem);
}

// Regression (round-1 review): the wafer.space top rule had no chip_top
// default.
TEST_CASE("wafer.space default top", "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const shuttle::ProgramProfile profile = builtin("waferspace-gf180mcu");
  CHECK(profile.top.kind == shuttle::TopRule::Kind::pattern);
  CHECK(profile.top.default_name == "chip_top");
  CHECK(profile.top.equals_file_stem);
}

// Regression (round-1 review): the IHP profiles listed 12 of the 17 tiles.
// Replays TAPEOUT-SHUTTLE-02's tile-table oracle for every Tiny Tapeout PDK:
// tt-support-tools @ 9d13ff3e tech/<pdk>/tile_sizes.yaml ("0 0 <w> <h>").
TEST_CASE("IHP Tiny Tapeout tile table: every profile's tiles are the PDK's tile_sizes.yaml",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  struct Tile {
    std::string name;
    double width;
    double height;
  };
  const std::vector<Tile> ihp{{"1x1", 202.08, 154.98},  {"1x2", 202.08, 313.74},  {"2x1", 419.52, 154.98},
                              {"2x2", 419.52, 313.74},  {"3x1", 636.96, 154.98},  {"3x2", 636.96, 313.74},
                              {"3x4", 636.96, 710.64},  {"4x1", 854.40, 154.98},  {"4x2", 854.40, 313.74},
                              {"4x4", 854.40, 710.64},  {"5x4", 1071.84, 710.64}, {"6x1", 1289.28, 154.98},
                              {"6x2", 1289.28, 313.74}, {"6x4", 1289.28, 710.64}, {"8x1", 1724.16, 154.98},
                              {"8x2", 1724.16, 313.74}, {"8x4", 1724.16, 710.64}};
  const std::vector<std::pair<std::string, std::vector<Tile>>> tables{
      {"tinytapeout-ihp-sg13g2", ihp},
      {"tinytapeout-ihp-sg13cmos5l", ihp},
      {"tinytapeout-sky130A",
       {{"1x1", 161.00, 111.52},
        {"1x2", 161.00, 225.76},
        {"2x2", 334.88, 225.76},
        {"3x2", 508.76, 225.76},
        {"3x4", 508.76, 511.36},
        {"4x2", 682.64, 225.76},
        {"4x4", 682.64, 511.36},
        {"5x4", 856.52, 511.36},
        {"6x2", 1030.40, 225.76},
        {"6x4", 1030.40, 511.36},
        {"8x2", 1378.16, 225.76},
        {"8x4", 1378.16, 511.36}}},
      {"tinytapeout-gf180mcuD",
       {{"1x1", 346.64, 160.72},
        {"2x1", 711.20, 160.72},
        {"1x2", 346.64, 325.36},
        {"2x2", 711.20, 325.36},
        {"3x2", 1075.76, 325.36},
        {"3x4", 1075.76, 736.96},
        {"4x2", 1440.32, 325.36},
        {"4x4", 1440.32, 736.96},
        {"4x6", 1440.32, 1148.56},
        {"4x8", 1440.32, 1560.16}}},
  };
  for (const auto& [id, expected] : tables) {
    INFO(id);
    const shuttle::ProgramProfile profile = builtin(id);
    REQUIRE(profile.slots.size() == expected.size());
    for (const Tile& tile : expected) {
      INFO(tile.name);
      const auto slot =
          std::find_if(profile.slots.begin(), profile.slots.end(), [&](const auto& s) { return s.name == tile.name; });
      REQUIRE(slot != profile.slots.end());
      CHECK(slot->width_um == tile.width);
      CHECK(slot->height_um == tile.height);
    }
  }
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

// Regression (round-1 review): the fuzz seed of tinytapeout-sky130A kept the
// old 7-tile table after the asset changed.
TEST_CASE("the fuzz seeds of the built-in profiles equal the assets",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const auto corpus =
      shuttle::test::data_dir() / ".." / ".." / ".." / ".." / "fuzz" / "corpus" / "fuzz_shuttle_profile";
  for (const std::string& id : kBuiltinIds) {
    INFO(id);
    CHECK(shuttle::test::read_text(corpus / (id + ".json")) == shuttle::test::builtin_json(id));
  }
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tapeout-shuttle-packages: Tiny Tapeout pin-template selection, the five
// combinations of TAPEOUT-SHUTTLE-03 (tt-support-tools @ 9d13ff3e
// precheck/precheck.py:462-478), on the built-in profiles' template lists.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "hefesto/tapeout/shuttle/profile/codes.hpp"
#include "hefesto/tapeout/shuttle/profile/tt_template.hpp"
#include "profile_test_support.hpp"

namespace shuttle = hefesto::tapeout::shuttle;
namespace codes = hefesto::tapeout::shuttle::profile_codes;
using shuttle::test::builtin;

namespace {

std::string select(const char* profile_id, shuttle::TtTemplateQuery query) {
  const auto result = shuttle::select_tt_template(builtin(profile_id), query);
  return result ? result.value() : result.error().code;
}

}  // namespace

TEST_CASE("IHP digital tile", "[cap:tapeout-shuttle-packages][req:Tiny Tapeout pin template selection]") {
  CHECK(select("tinytapeout-ihp-sg13g2", {"ihp-sg13g2", 0, false, "2x2"}) ==
        "tech/ihp-sg13g2/def/tt_block_2x2_pgvdd.def");
}

TEST_CASE("TAPEOUT-SHUTTLE-03: the other four template combinations",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout pin template selection]") {
  // sky130A digital: _pg.
  CHECK(select("tinytapeout-sky130A", {"sky130A", 0, false, "1x1"}) == "tech/sky130A/def/tt_block_1x1_pg.def");
  // gf180mcuD digital: _pgvdd.
  CHECK(select("tinytapeout-gf180mcuD", {"gf180mcuD", 0, false, "1x2"}) ==
        "tech/gf180mcuD/def/tt_block_1x2_pgvdd.def");
  // Analog without VAPWR: plain .def.
  CHECK(select("tinytapeout-sky130A", {"sky130A", 2, false, "2x2"}) == "tech/sky130A/def/analog/tt_analog_2x2.def");
  // Analog with VAPWR: _pgvaa where it exists (gf180mcuD), else _3v3 (sky130A).
  CHECK(select("tinytapeout-gf180mcuD", {"gf180mcuD", 1, true, "2x2"}) ==
        "tech/gf180mcuD/def/analog/tt_analog_2x2_pgvaa.def");
  CHECK(select("tinytapeout-sky130A", {"sky130A", 1, true, "1x2"}) ==
        "tech/sky130A/def/analog/tt_analog_1x2_3v3.def");
}

TEST_CASE("the PDK defaults to the profile's variant",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout pin template selection]") {
  CHECK(select("tinytapeout-ihp-sg13cmos5l", {"", 0, false, "1x1"}) ==
        "tech/ihp-sg13cmos5l/def/tt_block_1x1_pgvdd.def");
}

TEST_CASE("a template the profile does not list is refused",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout pin template selection]") {
  const std::string missing{codes::kTtTemplate};
  // No 7x7 tile.
  CHECK(select("tinytapeout-sky130A", {"sky130A", 0, false, "7x7"}) == missing);
  // ihp-sg13g2 has neither _pgvaa nor _3v3 analog templates at the pin.
  CHECK(select("tinytapeout-ihp-sg13g2", {"ihp-sg13g2", 1, true, "1x2"}) == missing);
  // A PDK the profile does not cover.
  CHECK(select("tinytapeout-sky130A", {"gf180mcuD", 0, false, "1x1"}) == missing);
  // A traversal in the tiles never reaches a file outside the list.
  CHECK(select("tinytapeout-sky130A", {"sky130A", 0, false, "../../x"}) == missing);
  // A profile with no Tiny Tapeout data.
  CHECK(select("chipfoundry-caravel", {"sky130A", 0, false, "1x1"}) == missing);
}

TEST_CASE("every listed template is bundled with the profile data",
          "[cap:tapeout-shuttle-packages][req:Tiny Tapeout pin template selection]") {
  for (const char* id : {"tinytapeout-sky130A", "tinytapeout-gf180mcuD", "tinytapeout-ihp-sg13g2",
                         "tinytapeout-ihp-sg13cmos5l"}) {
    INFO(id);
    const auto data = shuttle::tt_template_data(builtin(id));
    REQUIRE(data);
    const std::filesystem::path root = std::filesystem::path{HEFESTO_SOURCE_DIR} / data.value().bundled;
    REQUIRE_FALSE(data.value().templates.empty());
    for (const std::string& file : data.value().templates) {
      INFO(file);
      CHECK(std::filesystem::is_regular_file(root / file));
    }
    for (const auto& slot : builtin(id).slots) {
      REQUIRE(slot.template_def.has_value());
      CHECK(slot.template_def->rfind(data.value().def_root + "/", 0) == 0);
    }
  }
}

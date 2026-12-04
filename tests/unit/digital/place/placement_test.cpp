// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Placing block instances (digital-flow-mixed-signal "Placing block
// instances"; tasks.md 5.1; golden DF-MS-01): exact decimal positions, the
// manufacturing-grid refusal with the nearest positions, DEF orientations
// through def-read's table, the MACROS aliases, default instance names and
// `block place`. Native: both magic-compat settings place identically.
// Owner: PLACE.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/place/place.hpp"
#include "place/place_fixture.hpp"

namespace db = hefesto::db;
namespace digital = hefesto::digital;
using digital::DecimalPoint;
using digital::DefOrientation;
using digital::PlacementGrid;
using digital::test::PlaceSession;

namespace {

/// The spec's grid: 1 internal unit = 0.005 um, manufacturing grid 0.005 um.
const PlacementGrid kSpecGrid{5, 5, 1};

}  // namespace

TEST_CASE("Place with orientation S",
          "[cap:digital-flow-mixed-signal][req:Placing block instances][golden:DF-MS-01]") {
  const db::Rect bbox{0, 0, 20000, 16000};
  const auto t = digital::placement_transform(bbox, DecimalPoint{"100", "50"}, DefOrientation::s, kSpecGrid);
  REQUIRE(t.ok());
  CHECK(db::apply(t.value(), bbox) == db::Rect{20000, 10000, 40000, 26000});
}

TEST_CASE("Off-grid position", "[cap:digital-flow-mixed-signal][req:Placing block instances][golden:DF-MS-01]") {
  const auto t =
      digital::placement_transform(db::Rect{0, 0, 10, 10}, DecimalPoint{"10.0025", "0"}, DefOrientation::n, kSpecGrid);
  REQUIRE_FALSE(t.ok());
  CHECK(t.error().code == digital::codes::kOffGrid);
  CHECK(t.error().text.find("(10.000, 0) and (10.005, 0) um") != std::string::npos);
}

TEST_CASE("Off-grid negative coordinates round toward the lower and upper multiples",
          "[cap:digital-flow-mixed-signal][req:Placing block instances]") {
  const auto t =
      digital::placement_transform(db::Rect{0, 0, 10, 10}, DecimalPoint{"5", "-0.0025"}, DefOrientation::n, kSpecGrid);
  REQUIRE_FALSE(t.ok());
  CHECK(t.error().text.find("(5, -0.005) and (5, 0.000) um") != std::string::npos);
}

TEST_CASE("Positions that are not decimals are refused",
          "[cap:digital-flow-mixed-signal][req:Placing block instances]") {
  for (const char* bad : {"1e3", "", "-", "1.2.3", "0x10", "1.0000000001", "99999999999"}) {
    INFO(bad);
    const auto t =
        digital::placement_transform(db::Rect{0, 0, 10, 10}, DecimalPoint{bad, "0"}, DefOrientation::n, kSpecGrid);
    CHECK_FALSE(t.ok());
  }
}

TEST_CASE("Every DEF orientation puts the lower-left corner on the position",
          "[cap:digital-flow-mixed-signal][req:Placing block instances]") {
  const db::Rect bbox{-100, 40, 300, 240};
  for (const char* name : {"N", "S", "E", "W", "FN", "FS", "FE", "FW"}) {
    INFO(name);
    const auto o = digital::parse_def_orientation(name);
    REQUIRE(o);
    CHECK(digital::orientation_name(*o) == name);
    const auto t = digital::placement_transform(bbox, DecimalPoint{"1.5", "2"}, *o, kSpecGrid);
    REQUIRE(t.ok());
    const db::Rect moved = db::apply(t.value(), bbox);
    CHECK(moved.x0 == 300);
    CHECK(moved.y0 == 400);
  }
  CHECK_FALSE(digital::parse_def_orientation("R90"));  // aliases are for MACROS only
}

TEST_CASE("MACROS orientation aliases map to DEF orientations",
          "[cap:digital-flow-mixed-signal][req:Placing block instances][golden:DF-MS-01]") {
  const std::vector<std::pair<const char*, DefOrientation>> aliases{
      {"R0", DefOrientation::n},   {"MY", DefOrientation::fn},  {"R90", DefOrientation::w},
      {"MXR90", DefOrientation::fw}, {"R180", DefOrientation::s}, {"MX", DefOrientation::fs},
      {"R270", DefOrientation::e}, {"MYR90", DefOrientation::fe}, {"FS", DefOrientation::fs}};
  for (const auto& [alias, expected] : aliases) {
    INFO(alias);
    CHECK(digital::orientation_from_macros(alias) == expected);
  }
  CHECK_FALSE(digital::orientation_from_macros("R45"));
}

TEST_CASE("Default instance names take the lowest free suffix",
          "[cap:digital-flow-mixed-signal][req:Placing block instances]") {
  PlaceSession s;
  db::CellDef* spm = s.block("spm_names", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  CHECK(digital::default_instance_name(*s.top, "spm") == "u_spm");
  s.place(*s.top, *spm, db::kIdentity, "u_spm");
  CHECK(digital::default_instance_name(*s.top, "spm") == "u_spm_1");
  s.place(*s.top, *spm, db::translation(2000, 0), "u_spm_2");
  CHECK(digital::default_instance_name(*s.top, "spm") == "u_spm_1");
  s.place(*s.top, *spm, db::translation(4000, 0), "u_spm_1");
  CHECK(digital::default_instance_name(*s.top, "spm") == "u_spm_3");
}

TEST_CASE("The technology's grids drive block placement",
          "[cap:digital-flow-mixed-signal][req:Placing block instances]") {
  PlaceSession s;
  const PlacementGrid grid = digital::placement_grid(s.editor);
  CHECK(grid.manufacturing_nm == 5);
  CHECK(grid.nm_per_unit_num * 1 == 5 * grid.nm_per_unit_den);
}

TEST_CASE("block place places a block and answers the instance name, in both magic-compat settings",
          "[cap:digital-flow-mixed-signal][req:Placing block instances][golden:DF-MS-01]") {
  for (const bool compat : {true, false}) {
    PlaceSession s{compat};
    s.block("spm_cmd", db::Rect{0, 0, 20000, 16000}, digital::test::spm_ports());
    const auto r = s.run("block place spm_cmd 100 50 S");
    INFO(digital::test::texts(r));
    REQUIRE(r.ok());
    CHECK(r.value.to_string() == "u_spm_cmd");
    const db::CellUse* use = db::find_use(*s.top, "u_spm_cmd");
    REQUIRE(use != nullptr);
    CHECK(db::apply(use->transform, db::Rect{0, 0, 20000, 16000}) == db::Rect{20000, 10000, 40000, 26000});
    const auto named = s.run("block place spm_cmd 0 0 FN -name core0");
    REQUIRE(named.ok());
    CHECK(named.value.to_string() == "core0");
  }
}

TEST_CASE("block place refuses an off-grid position and an unknown orientation, placing nothing",
          "[cap:digital-flow-mixed-signal][req:Placing block instances]") {
  PlaceSession s;
  s.block("spm_bad", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  const auto off = s.run("block place spm_bad 10.0025 0");
  CHECK_FALSE(off.ok());
  CHECK(digital::test::first_error_code(off) == "DIGITAL-PLACE-001");
  const auto orient = s.run("block place spm_bad 0 0 R90");
  CHECK_FALSE(orient.ok());
  CHECK(digital::test::first_error_code(orient) == "DIGITAL-PLACE-002");
  const auto missing = s.run("block place nosuch 0 0");
  CHECK_FALSE(missing.ok());
  CHECK(s.top->uses().empty());
}

TEST_CASE("block place is one undoable step", "[cap:digital-flow-mixed-signal][req:Placing block instances]") {
  PlaceSession s;
  s.block("spm_undo", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  REQUIRE(s.run("block place spm_undo 1 1").ok());
  REQUIRE(s.top->uses().size() == 1);
  REQUIRE(s.run("undo").ok());
  CHECK(s.top->uses().empty());
}

TEST_CASE("MACROS instances are placed with their aliases",
          "[cap:digital-flow-mixed-signal][req:Placing block instances][golden:DF-MS-01]") {
  PlaceSession s;
  db::CellDef* spm = s.block("spm_macros", db::Rect{0, 0, 20000, 16000}, digital::test::spm_ports());
  const std::vector<digital::MacroPlacement> list{{"u_a", {"100", "50"}, "R180"}, {"u_b", {"0", "0"}, "R90"}};
  const auto placed = digital::place_macro_instances(s.editor, *s.top, *spm, list);
  REQUIRE(placed.ok());
  REQUIRE(placed.value().size() == 2);
  const db::Rect box{0, 0, 20000, 16000};
  CHECK(db::apply(placed.value()[0]->transform, box) == db::Rect{20000, 10000, 40000, 26000});
  CHECK(db::apply(placed.value()[1]->transform, box) == db::Rect{0, 0, 16000, 20000});  // W: rotated 90 degrees
  const auto bad = digital::place_macro_instances(s.editor, *s.top, *spm, {{"u_c", {"0", "0"}, "Q"}});
  REQUIRE_FALSE(bad.ok());
  CHECK(bad.error().code == digital::codes::kBadOrientation);
}

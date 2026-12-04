// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The placement halo (digital-flow-mixed-signal "Placement halo and
// keep-out"; tasks.md 5.2; golden DF-MS-02): the manifest halo and `block
// halo`, the halo check over the technology's routing layers with paint
// connected to a block port skipped, and its warning in the DRC results
// through hook H5.
// Owner: PLACE.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/place/place.hpp"
#include "hefesto/drc/commands/reporting.hpp"
#include "place/place_fixture.hpp"

namespace db = hefesto::db;
namespace digital = hefesto::digital;
using digital::test::PlaceSession;

namespace {

// 1 internal unit = 5 nm: 2 um = 400 units, 1 um = 200 units.
constexpr db::Coord kUm = 200;

/// `top` with instance u_<name> of a 1000 x 1000 block at (5000, 5000)
/// whose manifest halo is `halo`.
const db::CellUse* halo_instance(PlaceSession& s, const std::string& name, const std::string& halo) {
  db::CellDef* block = s.block(name, db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  s.manifest(name, halo);
  return s.place(*s.top, *block, db::translation(5000, 5000), "u_" + name);
}

}  // namespace

TEST_CASE("Paint inside the halo",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out][golden:DF-MS-02]") {
  PlaceSession s;
  (void)halo_instance(s, "halo_a", "2");
  // A metal2 wire 1 um left of the block edge, not connected to any port.
  s.paint(*s.top, "metal2", db::Rect{5000 - kUm - 40, 5300, 5000 - kUm, 5700});
  const auto findings = digital::halo_findings(s.editor, *s.top);
  REQUIRE(findings.size() == 1);
  CHECK(findings[0].instance == "u_halo_a");
  CHECK(findings[0].diagnostic.code == digital::codes::kHaloIntrusion);
  CHECK(findings[0].area == db::Rect{4760, 5300, 4800, 5700});
  s.editor.box = db::Rect{4000, 4000, 7000, 7000};
  s.editor.box_root = s.top;
  const auto why = s.run("drc why");
  REQUIRE(why.ok());
  const std::string printed = digital::test::printed(why);
  CHECK(printed.find("halo of block instance u_halo_a (DIGITAL-PLACE-003)") != std::string::npos);
}

TEST_CASE("Paint connected to a block port is not a halo intrusion",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  PlaceSession s;
  (void)halo_instance(s, "halo_b", "2");
  // Port `a` is metal2 at (900..1000, 400..500): a wire leaving it to the right.
  s.paint(*s.top, "metal2", db::Rect{5950, 5420, 6600, 5480});
  CHECK(digital::halo_findings(s.editor, *s.top).empty());
}

TEST_CASE("Paint beyond the halo, a zero halo and non-routing types report nothing",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  PlaceSession s;
  (void)halo_instance(s, "halo_c", "2");
  s.paint(*s.top, "metal1", db::Rect{5000 - 3 * kUm, 5300, 5000 - 3 * kUm + 40, 5700});
  CHECK(digital::halo_findings(s.editor, *s.top).empty());
  PlaceSession z;
  (void)halo_instance(z, "halo_d", "0");
  z.paint(*z.top, "metal2", db::Rect{4990, 5300, 4999, 5700});
  CHECK(digital::halo_findings(z.editor, *z.top).empty());
}

TEST_CASE("block halo reads and sets the manifest halo",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  PlaceSession s;
  s.block("halo_e", db::Rect{0, 0, 1000, 1000}, digital::test::spm_ports());
  s.manifest("halo_e");
  auto r = s.run("block halo halo_e");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "0");
  r = s.run("block halo halo_e 2.50");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "2.5");
  CHECK(digital::block_halo(s.editor, "halo_e") == "2.5");
  CHECK_FALSE(s.run("block halo halo_e -1").ok());
  CHECK_FALSE(s.run("block halo halo_e 1e2").ok());
  CHECK(digital::block_halo(s.editor, "halo_e") == "2.5");
}

TEST_CASE("A halo is converted to whole internal units, rounded up",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  const digital::PlacementGrid grid{5, 5, 1};
  CHECK(digital::length_to_internal("2", grid).value() == 400);
  CHECK(digital::length_to_internal("0.001", grid).value() == 1);
  CHECK(digital::length_to_internal("0", grid).value() == 0);
  CHECK_FALSE(digital::length_to_internal("-1", grid).ok());
}

TEST_CASE("The halo overlay outlines each instance's box grown by its halo",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  PlaceSession s;
  (void)halo_instance(s, "halo_f", "2");
  const auto outlines = digital::halo_outlines(s.editor, *s.top);
  REQUIRE(outlines.size() == 1);
  CHECK(outlines[0].instance == "u_halo_f");
  CHECK(outlines[0].box == db::Rect{5000, 5000, 6000, 6000});
  CHECK(outlines[0].outline == db::Rect{4600, 4600, 6400, 6400});
}

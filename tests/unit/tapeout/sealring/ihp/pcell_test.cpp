// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IHP's sealring PCell as the default IHP ring (task 6.4; Q-TAPEOUT-13
// Verified from TAPEOUT-SEAL-07, capture run 50025353256): the port of
// sealring_code.py against hand-derived values of genLayout and the shape
// counts of the captured sq__pcell.gds (24 rectangles on each metal-like
// layer: 4 x (5 corner steps + 1) less the straight sides' overlap is not
// merged here, so 4 x 5 corner rectangles + 4 sides), the labels, and the
// command's default and `-magic` rings.
// Owner: IHP.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/tapeout/sealring/ihp/ihp.hpp"
#include "sealring_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace ihp = hefesto::tapeout::sealring::ihp;
namespace test = hefesto::tapeout::sealring::test;
namespace db = hefesto::db;
namespace cmd = hefesto::cmd;

namespace {

using Key = std::pair<int, int>;

std::map<Key, std::vector<db::Rect>> shapes_of(double x, double y) {
  std::map<Key, std::vector<db::Rect>> out;
  ihp::pcell_shapes(x, y, [&out](sr::GdsLayer layer, std::span<const db::Point> p) {
    out[{layer.layer, layer.datatype}].push_back(db::Rect{p[0].x, p[0].y, p[2].x, p[2].y});
  });
  return out;
}

bool has(const std::vector<db::Rect>& rects, const db::Rect& r) {
  return std::find(rects.begin(), rects.end(), r) != rects.end();
}

}  // namespace

TEST_CASE("the IHP PCell ring follows sealring_code.py", "[cap:tapeout-seal-ring][req:IHP seal ring assembly]") {
  const auto s = shapes_of(2000.0, 2000.0);
  // Each metal-like layer: 5 corner rectangles x 4 corners + 4 straight sides.
  for (const Key& layer : {Key{1, 0}, Key{14, 0}, Key{39, 0}, Key{8, 0}, Key{10, 0}, Key{30, 0}, Key{50, 0},
                          Key{67, 0}, Key{126, 0}, Key{134, 0}}) {
    INFO(layer.first << "/" << layer.second);
    CHECK(s.at(layer).size() == 24);
  }
  // Straight Metal1 on the left: metalOffset = 3 + 4.2 + 25 = 32.2 um wide 4.2, from corner_end 53.2 um.
  CHECK(has(s.at({8, 0}), db::Rect{32200, 53200, 36400, 1946800}));
  // Passiv: the first box of the corner at (corner_startx + edgeBox, edgeBox) .. (corner_end + edgeBox, 4.2 + 25).
  CHECK(has(s.at({9, 0}), db::Rect{46000, 25000, 78200, 29200}));
  // The EdgeSeal boundary is the die.
  CHECK(s.at({39, 4}) == std::vector<db::Rect>{db::Rect{0, 0, 2000000, 2000000}});
  // Cont (0.16 um): the left straight via at viaOffset - 0.1 = 34.2 um.
  CHECK(has(s.at({6, 0}), db::Rect{34200, 53200, 34360, 1946800}));
  CHECK_FALSE(s.contains({189, 4}));
}

TEST_CASE("the IHP PCell labels", "[cap:tapeout-seal-ring][req:IHP seal ring assembly]") {
  const auto texts = ihp::pcell_texts(2000.0, 2000.0);
  REQUIRE(texts.size() == 2);
  // As captured: the area divides um^2 by 1e12 (the PCell's own arithmetic).
  CHECK(texts[0].text == "Device registration size: x=2000.0 um ; y=2000.0 um\nCalculated area: 4.0e-06 sq mm");
  CHECK(texts[0].at == db::Point{5000, 5000});
  CHECK(texts[1].text == "PDK version: Unknown (Not a Git repo or Git not installed)");
  CHECK(texts[1].at == db::Point{5000, 1990000});
  CHECK((texts[0].layer == sr::GdsLayer{63, 0}));
}

TEST_CASE("the default IHP ring is the PCell, -magic the assembly", "[cap:tapeout-seal-ring][req:IHP seal ring assembly]") {
  // Q-TAPEOUT-13 (Verified, both modes): the PCell needs no PDK script; the
  // assembly still needs the checked scripts (none in this test PDK).
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c{"ihp-sg13g2", false};
    c.compat(compat);
    const cmd::CommandResult r = c.run("sealring generate ihp-sg13g2 1917.8 -dir /d");
    INFO(test::first_code(r) << ": " << test::first_text(r));
    REQUIRE(r.ok());
    CHECK(r.value == cmd::Value{"sealring"});
    // The die is 1917.8 + 82.2 = 2000 um: FIXED_BBOX in 5 nm units.
    CHECK(c.file("/d/sealring.mag").find("string FIXED_BBOX 0 0 400000 400000\n") != std::string::npos);
    CHECK(c.exists("/d/sealring.gds"));
    CHECK(test::first_code(c.run("sealring generate ihp-sg13g2 1917.8 -dir /d")) == "TAPEOUT-SEALRING-020");
    CHECK(test::first_code(c.run("sealring generate ihp-sg13g2 1917.8 -magic -dir /m")) == "TAPEOUT-SEALRING-011");
    CHECK_FALSE(c.exists("/m/sealring_complete.mag"));
  }
  sr::RingRequest e;
  e.recipe = "ihp-sg13g2";
  e.width = sr::Decimal::microns(1000);
  e.height = sr::Decimal::microns(1500);
  e.separation = sr::Decimal::microns(5);
  CHECK(ihp::pcell_die_nm(e) == std::array<db::Coord, 2>{1092200, 1592200});
}

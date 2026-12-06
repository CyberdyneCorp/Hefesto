// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The native IHP cells and generate_seal.py's assembly as data (no
// session): the side cell's steps, the corner table, the version key and
// the assembly's square test, sizes and placements (Q-TAPEOUT-32, -33,
// -34). Hand-derived oracles state their arithmetic.
// Owner: IHP.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/pdk/sha256.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/sealring/ihp/ihp.hpp"
#include "reference_data.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace ihp = hefesto::tapeout::sealring::ihp;
namespace db = hefesto::db;
namespace platform = hefesto::platform;

namespace {

db::Rect rect_of(const ihp::CellSpec& cell, std::string_view layer, std::size_t nth = 0) {
  for (const ihp::PaintedRect& p : cell.paint) {
    if (p.layer == layer && nth-- == 0) {
      return p.rect;
    }
  }
  FAIL("no rectangle on " << layer);
  return {};
}

sr::RingRequest frame(std::int64_t w_um, sr::Decimal h, std::int64_t e_um = 0) {
  sr::RingRequest r;
  r.recipe = "ihp-sg13g2";
  r.width = sr::Decimal::microns(w_um);
  r.height = h;
  r.separation = sr::Decimal::microns(e_um);
  return r;
}

const ihp::Placement& placed(const ihp::Assembly& a, std::string_view instance) {
  for (const ihp::Placement& p : a.instances) {
    if (p.instance == instance) {
      return p;
    }
  }
  FAIL("no instance " << instance);
  return a.instances.front();
}

}  // namespace

TEST_CASE("the default side cell", "[cap:tapeout-seal-ring][req:IHP seal ring cells]") {
  const auto side = ihp::ihp_side_cell(ihp::kDefaultSideLength, "");
  REQUIRE(side.ok());
  CHECK(side.value().name == "sealring_side");
  CHECK(rect_of(side.value(), "metal7") == db::Rect{0, 0, 21600, 700});
  CHECK(side.value().fixed_bbox == db::Rect{0, -1440, 21600, 700});
  CHECK(side.value().paint.size() == 24);
  CHECK(rect_of(side.value(), "seal") == db::Rect{0, -1440, 21600, -600});
  CHECK(rect_of(side.value(), "sealvia6") == db::Rect{0, 260, 21600, 440});
  CHECK(rect_of(side.value(), "psubdiff", 1) == db::Rect{0, 0, 21600, 260});
}

TEST_CASE("a custom side length", "[cap:tapeout-seal-ring][req:IHP seal ring cells]") {
  const auto side = ihp::ihp_side_cell(50000, "_long");
  REQUIRE(side.ok());
  CHECK(side.value().name == "sealring_side_long");
  CHECK(rect_of(side.value(), "pwell") == db::Rect{-26, -26, 50026, 726});
  CHECK(ihp::ihp_side_cell(0, "").error().code == "TAPEOUT-SEALRING-003");
}

TEST_CASE("the corner cell is the script's 219 paint steps", "[cap:tapeout-seal-ring][req:IHP seal ring cells]") {
  const auto corner = ihp::ihp_corner_cell();
  REQUIRE(corner.ok());
  CHECK(corner.value().name == "sealring_corner");
  CHECK(corner.value().paint.size() == 219);
  CHECK(corner.value().fixed_bbox == db::Rect{-1440, -1440, 4200, 4200});
  CHECK(corner.value().paint.front().layer == "pwell");
  CHECK(corner.value().paint.front().rect == db::Rect{-26, 3351, 1601, 4226});
  CHECK(corner.value().paint.back().layer == "seal");
  CHECK(corner.value().paint.back().rect == db::Rect{2060, -1440, 4200, -740});
}

TEST_CASE("the native cells are keyed to the scripts' digests", "[cap:tapeout-seal-ring][req:IHP seal ring cells]") {
  platform::MemoryFileSystem fs;
  const sr::sky130::PdkPaths pdk{"/pdk/ihp-sg13g2/libs.tech/magic", "ihp-sg13g2"};
  CHECK_FALSE(ihp::native_matches(fs, pdk));  // no scripts
  REQUIRE(fs.create_directories(pdk.magic_dir).ok());
  REQUIRE(fs.write_atomic(pdk.magic_dir / "sealring_side.tcl", "paint metal1\n").ok());
  REQUIRE(fs.write_atomic(pdk.magic_dir / "sealring_corner.tcl", "paint metal1\n").ok());
  CHECK_FALSE(ihp::native_matches(fs, pdk));  // other digests
  CHECK(ihp::checked_side_digest().size() == 64);
  CHECK(ihp::checked_corner_digest().size() == 64);
  const auto variant = hefesto::test::pinned_ihp_sg13g2();
  if (!variant) {
    SKIP("the pinned ihp-sg13g2 PDK is not in .cache/pdks (scripts/fetch_pdk.py ihp)");
  }
  platform::LocalFileSystem disk;
  CHECK(ihp::native_matches(disk, sr::sky130::PdkPaths{*variant / "libs.tech/magic", "ihp-sg13g2"}));
}

TEST_CASE("a non-square IHP frame", "[cap:tapeout-seal-ring][req:IHP seal ring assembly]") {
  const auto a = ihp::assemble(frame(1000, sr::Decimal::microns(1500)));
  REQUIRE(a.ok());
  CHECK_FALSE(a.value().square);
  // u2i(10.8) = 2160; iwidth = u2i(1000) + 2160 = 202160; iheight = u2i(1500) + 2160 = 302160.
  CHECK(a.value().separation == 2160);
  CHECK(a.value().iwidth == 202160);
  CHECK(a.value().iheight == 302160);
  REQUIRE(a.value().sides.size() == 2);
  CHECK(a.value().sides[0].name == "sealring_side_topbottom");
  CHECK(a.value().sides[0].fixed_bbox.x1 == 202160 - 7000);
  CHECK(a.value().sides[1].name == "sealring_side_leftright");
  CHECK(a.value().sides[1].fixed_bbox.x1 == 302160 - 7000);
  const ihp::Placement& ne = placed(a.value(), "sealring_corner_ne");
  CHECK(ne.cell == "sealring_corner");
  CHECK(ne.rotation == 180);
  CHECK(ne.x == 202160 - 1360);
  CHECK(ne.y == 302160 - 1360);
  CHECK(placed(a.value(), "sealring_side_e").x == 202160 + 2140);
  CHECK(placed(a.value(), "sealring_side_n").cell == "sealring_side_topbottom");
  REQUIRE(a.value().instances.size() == 8);
  CHECK(a.value().instances[0].instance == "sealring_corner_sw");
  CHECK(a.value().instances[7].instance == "sealring_corner_ne");
}

TEST_CASE("a square frame typed two ways", "[cap:tapeout-seal-ring][req:IHP seal ring assembly]") {
  // Q-TAPEOUT-34 (both modes; the assembly has no compat input): 1000 and
  // 1000.0 are equal numbers, so the frame is square.
  sr::RingRequest r = frame(1000, sr::Decimal{1'000'000'000});
  const auto a = ihp::assemble(r);
  REQUIRE(a.ok());
  CHECK(a.value().square);
  REQUIRE(a.value().sides.size() == 1);
  CHECK(a.value().sides[0].name == "sealring_side");
  CHECK(placed(a.value(), "sealring_side_w").cell == "sealring_side");
}

TEST_CASE("the square frame's height, both branches", "[cap:tapeout-seal-ring][req:IHP seal ring assembly]") {
  // Q-TAPEOUT-33: the reference adds the separation twice (iwidth +
  // separation); the fix uses u2i(H) + separation. The capture of
  // TAPEOUT-SEAL-10 showed the open ring, so the fix is the decided branch.
  CHECK(ihp::square_height(false, 202160, 200000, 2160) == 204320);
  CHECK(ihp::square_height(true, 202160, 200000, 2160) == 202160);
  CHECK(ihp::kSquareHeightFixed);
  const auto a = ihp::assemble(frame(1000, sr::Decimal::microns(1000)));
  REQUIRE(a.ok());
  CHECK(a.value().iheight == a.value().iwidth);
  CHECK(placed(a.value(), "sealring_corner_nw").y == 202160 - 1360);
}

TEST_CASE("the padframe offset inside sealring_complete", "[cap:tapeout-seal-ring][req:Wrap chip for every recipe]") {
  // band 2140 + separation / 2: E = 0 gives 2140 + 1080; E = 5 gives u2i(20.8) = 4160, 2140 + 2080.
  CHECK(ihp::padframe_offset(frame(1000, sr::Decimal::microns(1000))) == 3220);
  CHECK(ihp::padframe_offset(frame(1000, sr::Decimal::microns(1000), 5)) == 4220);
}

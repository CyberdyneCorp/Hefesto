// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// generate_seal.py's assembly ("IHP seal ring assembly"; Q-TAPEOUT-32, -33,
// -34): the separation, the side lengths, the square test and the eight
// instances of sealring_complete with the reference's names, rotations and
// positions, in internal units of ihp-sg13g2.
// (IHP ref: ihp-sg13g2/libs.tech/magic/generate_seal.py:108-190)
// Owner: IHP.

#include <string>
#include <utility>

#include "hefesto/tapeout/sealring/ihp/ihp.hpp"
#include "tapeout/sealring/recipe/geometry.hpp"

namespace hefesto::tapeout::sealring::ihp {

namespace {

// The side length is the frame dimension less what the corners share.
constexpr std::int64_t kCornerShare = 7000;
// generate_seal.py's fixed offsets.
constexpr db::Coord kSideStart = 5640;
constexpr std::int64_t kCornerBack = 1360;
constexpr std::int64_t kSideOut = 2140;

db::Coord c(std::int64_t v) {
  return static_cast<db::Coord>(v);
}

std::vector<Placement> placements(const Assembly& a, const std::string& bottom_top, const std::string& left_right) {
  const std::string corner{kCorner};
  return {
      {"sealring_corner_sw", corner, 0, 0, 0},
      {"sealring_side_s", bottom_top, 0, kSideStart, 0},
      {"sealring_side_w", left_right, 90, 0, kSideStart},
      {"sealring_corner_se", corner, 270, c(a.iwidth - kCornerBack), 0},
      {"sealring_side_e", left_right, 270, c(a.iwidth + kSideOut), kSideStart},
      {"sealring_corner_nw", corner, 90, 0, c(a.iheight - kCornerBack)},
      {"sealring_side_n", bottom_top, 180, kSideStart, c(a.iheight + kSideOut)},
      {"sealring_corner_ne", corner, 180, c(a.iwidth - kCornerBack), c(a.iheight - kCornerBack)},
  };
}

}  // namespace

std::int64_t square_height(bool fixed, std::int64_t iwidth, std::int64_t u2i_height,
                           std::int64_t separation) noexcept {
  return fixed ? u2i_height + separation : iwidth + separation;
}

diag::Outcome<Assembly> assemble(const RingRequest& request) {
  Assembly a;
  a.separation = ihp_separation_units(request.separation);
  const std::int64_t w = ihp_u2i(request.width.to_double());
  const std::int64_t h = ihp_u2i(request.height.to_double());
  a.square = w == h;  // Q-TAPEOUT-34: the parsed values, not the typed text
  a.iwidth = w + a.separation;
  a.iheight = a.square ? square_height(kSquareHeightFixed, a.iwidth, h, a.separation) : h + a.separation;
  if (a.square) {
    auto side = ihp_side_cell(c(a.iwidth - kCornerShare), "");
    if (!side) {
      return side.error();
    }
    a.sides.push_back(std::move(side).value());
    a.instances = placements(a, a.sides[0].name, a.sides[0].name);
    return a;
  }
  auto bottom_top = ihp_side_cell(c(a.iwidth - kCornerShare), "_topbottom");
  auto left_right = ihp_side_cell(c(a.iheight - kCornerShare), "_leftright");
  if (!bottom_top) {
    return bottom_top.error();
  }
  if (!left_right) {
    return left_right.error();
  }
  a.sides.push_back(std::move(bottom_top).value());
  a.sides.push_back(std::move(left_right).value());
  a.instances = placements(a, a.sides[0].name, a.sides[1].name);
  return a;
}

std::int64_t padframe_offset(const RingRequest& request) {
  return kIhpBand + (ihp_separation_units(request.separation) / 2);
}

}  // namespace hefesto::tapeout::sealring::ihp

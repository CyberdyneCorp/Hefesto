// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Request validation ("Seal ring input validation", "Seal ring input
// limits"; design D4, D13; Q-TAPEOUT-12, -41), the same in both
// magic-compat modes: positivity, the separation range, grid snapping to
// the nearest larger on-grid size (kept off-grid with `-exact`), the die
// side limit and the recipe's minimum.
// Owner: RECIPE.

#include <cmath>
#include <cstdint>
#include <string>

#include "hefesto/tapeout/sealring/codes.hpp"
#include "tapeout/sealring/recipe/geometry.hpp"
#include "hefesto/tapeout/sealring/recipe/limits.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::tapeout::sealring {

namespace {

// sky130: fwidth >= 50 µm, so that nslots >= 0 (the chip itself >= 38 µm).
constexpr Decimal kSky130MinRing = Decimal::microns(50);
constexpr Decimal kSky130Band = Decimal::microns(12);

std::string um(const Decimal& d) {
  return d.to_string() + " µm";
}

diag::Diagnostic too_small(const Recipe& recipe, std::string_view what, const Decimal& value, std::string_view minimum) {
  return diag::make(codes::kSize, recipe.name + " seal ring: " + std::string{what} + " " + um(value) +
                                      " is too small; the minimum " + std::string{what} + " is " +
                                      std::string{minimum});
}

Decimal snap_up(const Decimal& value, db::Coord grid_nm) {
  const std::int64_t step = std::int64_t{grid_nm} * 1000;
  if (step <= 0) {
    return value;
  }
  return Decimal{((value.micro + step - 1) / step) * step};
}

diag::Status check_positive(const Decimal& value) {
  if (value.micro > 0) {
    return diag::Done{};
  }
  return diag::make(codes::kSize, "invalid size \"" + value.to_string() + "\": must be positive");
}

diag::Status check_separation(const Recipe& recipe, const Decimal& separation) {
  if (recipe.kind != Kind::ihp_side_corner || (separation.micro >= 0 && separation <= limits::kMaxSeparation)) {
    return diag::Done{};
  }
  return diag::make(codes::kLimit, "separation " + um(separation) + " is outside 0..1000 µm");
}

diag::Status check_side_limit(const Recipe& recipe, const RingRequest& request, const Decimal& side) {
  const Decimal outer = outer_side(recipe, request, side);
  if (outer <= limits::kMaxSide) {
    return diag::Done{};
  }
  return diag::make(codes::kLimit, "die side " + um(outer) + " exceeds the 50 000 µm limit");
}

diag::Status check_sky130_minimum(const Recipe& recipe, const RingRequest& request, const Decimal& side,
                                  std::string_view dimension) {
  const Decimal ring = request.outer ? side : Decimal{side.micro + kSky130Band.micro};
  if (ring >= kSky130MinRing) {
    return diag::Done{};
  }
  if (request.outer) {
    return too_small(recipe, "outer " + std::string{dimension}, side, "50 µm");
  }
  return too_small(recipe, "chip " + std::string{dimension}, side, "38 µm");
}

// ihp-sg13g2: iwidth - 7000 > 0 (a side cell of positive length) and the
// outer side, iwidth + 4280, at least two corner spans (2 x 5640): both
// hold from iwidth >= 7001 internal units (5 nm) up.
diag::Status check_ihp_minimum(const Recipe& recipe, const RingRequest& request, const Decimal& side,
                               std::string_view dimension) {
  const std::int64_t inner = ihp_inner_units(side, request.separation);
  if (inner >= kIhpMinInner) {
    return diag::Done{};
  }
  const std::int64_t minimum_units = kIhpMinInner - ihp_separation_units(request.separation);
  return too_small(recipe, "padframe " + std::string{dimension}, side,
                   um(Decimal{minimum_units * kIhpUnitMicro}));
}

diag::Status check_gf180_minimum(const Recipe& recipe, const RingRequest& request, const Decimal& side) {
  if (!request.outer || side.micro > 2 * std::int64_t{recipe.ring_per_side_nm} * 1000) {
    return diag::Done{};
  }
  return diag::make(codes::kSize, recipe.name + " seal ring: " + um(side) + " is too small for the ring");
}

diag::Status check_minimum(const Recipe& recipe, const RingRequest& request, const Decimal& side,
                           std::string_view dimension) {
  switch (recipe.kind) {
    case Kind::sky130_quadrant:
      return check_sky130_minimum(recipe, request, side, dimension);
    case Kind::ihp_side_corner:
      return check_ihp_minimum(recipe, request, side, dimension);
    case Kind::native_gf180:
      return check_gf180_minimum(recipe, request, side);
  }
  return diag::Done{};
}

// One side: positive, snapped (unless exact), under the limit, at least the minimum.
diag::Outcome<Decimal> validate_side(const Recipe& recipe, const RingRequest& request, const Decimal& side,
                                     std::string_view dimension) {
  if (auto positive = check_positive(side); !positive) {
    return positive.error();
  }
  const Decimal snapped = request.exact ? side : snap_up(side, recipe.grid_nm);
  if (auto limit = check_side_limit(recipe, request, snapped); !limit) {
    return limit.error();
  }
  if (auto minimum = check_minimum(recipe, request, snapped, dimension); !minimum) {
    return minimum.error();
  }
  return snapped;
}

}  // namespace

Decimal outer_side(const Recipe& recipe, const RingRequest& request, const Decimal& side) {
  switch (recipe.kind) {
    case Kind::sky130_quadrant:
      return request.outer ? side : Decimal{side.micro + kSky130Band.micro};
    case Kind::ihp_side_corner:
      return Decimal{(ihp_inner_units(side, request.separation) + kIhpOuterExtra) * kIhpUnitMicro};
    case Kind::native_gf180:
      return request.outer ? side : Decimal{side.micro + 2 * std::int64_t{recipe.ring_per_side_nm} * 1000};
  }
  return side;
}

std::int64_t ihp_u2i(double microns) {
  // magic::u2i of ihp-sg13g2-util.tcl: round(value / 0.005), Tcl's round()
  // (half away from zero, as std::round).
  return static_cast<std::int64_t>(std::round(microns / 0.005));
}

std::int64_t ihp_separation_units(const Decimal& separation) {
  // generate_seal.py: [magic::u2i [expr {10.8 + 2.0 * E}]].
  return ihp_u2i(10.8 + 2.0 * separation.to_double());
}

std::int64_t ihp_inner_units(const Decimal& side, const Decimal& separation) {
  return ihp_u2i(side.to_double()) + ihp_separation_units(separation);
}

diag::Outcome<RingRequest> validate(const Recipe& recipe, const RingRequest& request) {
  RingRequest out = request;
  if (auto separation = check_separation(recipe, request.separation); !separation) {
    return separation.error();
  }
  auto width = validate_side(recipe, request, request.width, "width");
  if (!width) {
    return width.error();
  }
  auto height = validate_side(recipe, request, request.height, "height");
  if (!height) {
    return height.error();
  }
  out.width = width.value();
  out.height = height.value();
  return out;
}

std::vector<diag::Diagnostic> request_warnings(const Recipe& recipe, const RingRequest& request) {
  std::vector<diag::Diagnostic> out;
  // Q-TAPEOUT-71 (approved 2026-12-02): an on-grid size can round the two
  // ways too (1000.005), so the warning is given with and without -exact.
  if (recipe.kind != Kind::sky130_quadrant) {
    return out;
  }
  const sky130::Sky130Dims dims =
      sky130::sky130_dims(request.width.to_double(), request.height.to_double(), request.outer);
  if (dims.aligned()) {
    return out;
  }
  std::string what;
  if (dims.dwidth != 2 * dims.swidth) {
    what = "dwidth " + std::to_string(dims.dwidth) + " != 2*swidth " + std::to_string(dims.swidth);
  }
  if (dims.dheight != 2 * dims.sheight) {
    what += (what.empty() ? "" : ", ") + std::string{"dheight "} + std::to_string(dims.dheight) + " != 2*sheight " +
            std::to_string(dims.sheight);
  }
  out.push_back(diag::make(codes::kMisaligned, std::string{request.exact ? "-exact size " : "size "} +
                                                   request.width.to_string() + " x " +
                                                   request.height.to_string() + " µm: " + what +
                                                   ": the mirrored seal ring quadrants are misaligned by 5 nm "
                                                   "(as the reference generator's)"));
  return out;
}

}  // namespace hefesto::tapeout::sealring

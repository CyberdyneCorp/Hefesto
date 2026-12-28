// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The canonical frame of a plow (capability plow, Terminology "Canonical
// frame"): plowSetTrans's Geo90Transform (north), Geo270Transform (south),
// Geo180Transform (west) and the identity (east), and their inverses.
//
// Ported from Magic VLSI 8.3.694 plow/PlowMain.c (plowSetTrans) and
// utils/geometry.c (Geo90Transform, Geo180Transform, Geo270Transform),
// Copyright (C) 1985, 1990 Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: PLANE (openspec/changes/m12-plowing design D3).

#include "hefesto/plow/plane/working_planes.hpp"

namespace hefesto::plow {

namespace {

// {a, b, c, d, e, f}: x' = a x + b y + c, y' = d x + e y + f.
constexpr db::Transform kGeo90{0, 1, 0, -1, 0, 0};
constexpr db::Transform kGeo180{-1, 0, 0, 0, -1, 0};
constexpr db::Transform kGeo270{0, -1, 0, 1, 0, 0};

}  // namespace

db::Transform to_canonical(PlowDirection direction) noexcept {
  switch (direction) {
    case PlowDirection::north:
      return kGeo90;
    case PlowDirection::south:
      return kGeo270;
    case PlowDirection::west:
      return kGeo180;
    case PlowDirection::east:
      break;
  }
  return db::kIdentity;
}

db::Transform from_canonical(PlowDirection direction) noexcept {
  return db::invert(to_canonical(direction));
}

}  // namespace hefesto::plow

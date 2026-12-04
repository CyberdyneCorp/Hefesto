// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The geometry of a straight supply strap (digital-flow-mixed-signal
// "Supply hookup"; Q-DIGITAL-34): from the pin's edge straight to the
// user's point on a parent rail along one axis, as wide as the pin across
// that axis and at least the layer's minimum width (grown about the pin's
// centre). A point that is beside the pin on neither axis needs a bend and
// is refused; so is a point inside the pin (nothing to draw).
//
// Owner: PLACE (m10-digital-flow round 1, task 5.5).

#pragma once

#include <optional>

#include "hefesto/db/geometry.hpp"

namespace hefesto::digital::supply_detail {

enum class StrapRefusal : std::uint8_t { needs_bend, inside_pin };

struct StrapShape {
  std::optional<db::Rect> rect;  // set on success
  StrapRefusal refusal = StrapRefusal::needs_bend;
};

/// The strap from `pin` (parent coordinates) to `point`, `min_width`
/// internal units wide at least.
[[nodiscard]] StrapShape strap_shape(const db::Rect& pin, const db::Point& point, db::Coord min_width);

}  // namespace hefesto::digital::supply_detail

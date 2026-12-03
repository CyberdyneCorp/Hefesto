// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Native lattice fill for KLayout-only PDKs (capability
// tapeout-fill-and-density "Native fill for KLayout-only PDKs";
// Q-TAPEOUT-7, -8, -52; design D8 and "Area contracts" NATIVE). Scaffold
// declarations; they answer CORE-NOTIMPL-011 (place_window: no cells) until
// NATIVE lands.
//
// Owner: NATIVE.

#pragma once

#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/fill.hpp"
#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"

namespace hefesto::tapeout::fill {

/// One fill layer's lattice in internal units, with its target.
struct LayerPlan {
  const FillLayer* layer = nullptr;
  db::Coord cell = 0;
  db::Coord pitch = 0;
  db::Coord drawn_spacing = 0;
  double target = 0.0;
};

/// The cells placed in one window and the density reached.
struct WindowFill {
  std::vector<db::Rect> cells;
  double density = 0.0;
  bool reached_target = false;
};

/// Places lattice cells in `window`, sites row-major from the lattice
/// origin, until the target is reached or no legal site remains. Pure.
[[nodiscard]] WindowFill place_window(const LayerPlan& plan, const db::Rect& window,
                                      const Obstructions& obstructions);

[[nodiscard]] diag::Outcome<FillResult> generate_native(const FillRequest& request);

}  // namespace hefesto::tapeout::fill

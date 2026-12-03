// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-tapeout-fill tasks.md 2.2): each
// answers CORE-NOTIMPL-011 until NATIVE lands (tasks.md 8.1-8.2).
//
// Owner: NATIVE.

#include "hefesto/tapeout/fill/native/native.hpp"

#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

WindowFill place_window(const LayerPlan& /*plan*/, const db::Rect& /*window*/,
                        const Obstructions& /*obstructions*/) {
  return {};
}

diag::Outcome<FillResult> generate_native(const FillRequest& /*request*/) {
  return not_implemented("native lattice fill");
}

}  // namespace hefesto::tapeout::fill

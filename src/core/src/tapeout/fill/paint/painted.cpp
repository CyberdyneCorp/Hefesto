// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-fill tasks.md 2.2): answers
// CORE-NOTIMPL-011 until GFFILL lands (tasks.md 5.4).
//
// Owner: GFFILL.

#include "hefesto/tapeout/fill/paint/painted.hpp"

#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

diag::Outcome<FillResult> generate_painted(const FillRequest& /*request*/) {
  return not_implemented("gf180mcu painted fill");
}

}  // namespace hefesto::tapeout::fill

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs (openspec/changes/m13-tapeout-fill tasks.md 2.2): each
// answers CORE-NOTIMPL-011 until its workstream lands.
//
// Owner: GFFILL.

#include "hefesto/tapeout/fill/paint/painted.hpp"
#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

diag::Outcome<FillResult> generate_painted(const FillRequest& /*request*/) {
  return not_implemented("magic-paint-style fill");
}

}  // namespace hefesto::tapeout::fill

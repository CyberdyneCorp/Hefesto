// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The common grid of two or more sides (capability
// hefesto-collaboration-and-diff "Structural layout diff", units; Q-COLLAB-3;
// openspec/changes/m10-diff-collab design D5): with each side's unit
// reduced to p/q lambda, the common unit is gcd(p...) / lcm(q...) lambda,
// the coarsest grid on which every side is exact. Each side's coordinates
// are multiplied by its unit divided by the common unit (an integer), with
// checked 64-bit arithmetic: an overflow is COLLAB-SNAP-003.
//
// Owner: SNAPSHOT.

#pragma once

#include <span>

#include "hefesto/collab/snapshot/snapshot.hpp"
#include "hefesto/diag/outcome.hpp"

namespace hefesto::collab {

/// The common grid of `grids` (at least one); nullopt when the lcm of the
/// denominators overflows 64 bits.
[[nodiscard]] diag::Outcome<Grid> common_grid(std::span<const Grid> grids);

/// Puts `snapshot` on `target`, which must divide its grid (a grid from
/// common_grid()). Every scaled value is multiplied by the factor; on
/// overflow nothing is changed and COLLAB-SNAP-003 is returned.
[[nodiscard]] diag::Status rescale(Snapshot& snapshot, const Grid& target);

}  // namespace hefesto::collab

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Rectilinear regions for the layout diff (openspec/changes/m10-diff-collab
// design D5, D6): the canonical form of a set of rectangles, boolean
// operations by a strip sweep (no tile plane), exact areas, and the
// difference regions of "Visual diff": connected components (touching edges
// and corners join) in reading order (Q-COLLAB-18).
//
// A canonical region is a list of disjoint rectangles forming maximal
// horizontal strips: each horizontal band is cut into maximal x intervals,
// vertically adjacent pieces with the same x interval are merged, and the
// list is sorted by bottom, then left. Two equal point sets have the same
// canonical list.
//
// Owner: DIFF.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "hefesto/collab/snapshot/snapshot.hpp"

namespace hefesto::collab::regions {

/// The canonical form of the union of `boxes` (which may overlap).
[[nodiscard]] std::vector<Box> canonical(std::span<const Box> boxes);

/// a \ b for canonical regions (the result is canonical).
[[nodiscard]] std::vector<Box> subtract(std::span<const Box> a, std::span<const Box> b);

/// a ∪ b for canonical regions.
[[nodiscard]] std::vector<Box> unite(std::span<const Box> a, std::span<const Box> b);

/// a ∩ b for canonical regions.
[[nodiscard]] std::vector<Box> intersect(std::span<const Box> a, std::span<const Box> b);

/// The exact area of disjoint rectangles; false when it overflows 64 bits.
[[nodiscard]] bool area(std::span<const Box> boxes, std::int64_t& out);

/// One difference region: a connected component of the changed area.
struct Component {
  Box box;                    // bounding box of the component
  Box first;                  // its first rectangle in canonical order
  std::vector<std::size_t> members;  // indices into the input of components()
};

/// The connected components of `boxes` (closed rectangles: touching edges
/// and corners join; 8-connectivity), each with its bounding box, ordered by
/// box top descending, then box left ascending, then the first rectangle
/// (a total order). At most `limit` components are returned; `truncated`
/// is set when there were more.
[[nodiscard]] std::vector<Component> components(std::span<const Box> boxes, std::size_t limit, bool& truncated);

}  // namespace hefesto::collab::regions

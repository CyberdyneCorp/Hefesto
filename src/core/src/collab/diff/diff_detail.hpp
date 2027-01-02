// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to the diff engine: the per-category comparisons that
// diff_cells() assembles (paint.cpp, keyed.cpp) and the instance geometry
// shared with the flat scope (scope.cpp).
//
// Owner: DIFF.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/collab/report/report.hpp"
#include "hefesto/collab/snapshot/snapshot.hpp"

namespace hefesto::collab::diff_detail {

/// Saturating arithmetic: crafted files may carry any 64-bit value, and the
/// diff of such a file must not overflow (the result is then only clamped).
[[nodiscard]] std::int64_t sat_add(std::int64_t a, std::int64_t b) noexcept;
[[nodiscard]] std::int64_t sat_mul(std::int64_t a, std::int64_t b) noexcept;

/// Paint XOR per written type (design D6), sorted by type; types without a
/// difference are left out, and so is kCheckPaint.
using PaintByType = std::map<std::string, TypePaint, std::less<>>;
[[nodiscard]] std::vector<PaintDiff> diff_paint(const PaintByType& a, const PaintByType& b);

/// The metadata items of kCheckPaint (Q-COLLAB-30): `checkpaint added` and
/// `checkpaint removed`, with the areas in square units of the sides' grid.
void diff_checkpaint(const PaintByType& a, const PaintByType& b, std::vector<MetadataDiff>& out);

/// Instances by id with the rename pass (Q-COLLAB-4), sorted by id.
[[nodiscard]] std::vector<InstanceDiff> diff_instances(const std::vector<UseRec>& a, const std::vector<UseRec>& b);

/// Labels and ports with multiplicity (Q-COLLAB-5).
[[nodiscard]] std::vector<LabelDiff> diff_labels(const std::vector<LabelRec>& a, const std::vector<LabelRec>& b);

[[nodiscard]] std::vector<NamedDiff> diff_properties(const Snapshot& a, const Snapshot& b);
[[nodiscard]] std::vector<NamedDiff> diff_elements(const Snapshot& a, const Snapshot& b);

/// The metadata category (Q-COLLAB-6): cell timestamp, magscale, and the use
/// blocks' timestamp, box, path and lock of instances present on both sides
/// (renamed pairs included), then diff_checkpaint().
[[nodiscard]] std::vector<MetadataDiff> diff_metadata(const Snapshot& a, const Snapshot& b);

/// The bounding box of `use` (its child box, every array element) in the
/// parent's coordinates.
[[nodiscard]] Box placed_box(const UseRec& use);

/// Applies a use's transform to a point.
[[nodiscard]] std::pair<std::int64_t, std::int64_t> apply(const std::array<std::int64_t, 6>& t, std::int64_t x,
                                                         std::int64_t y);

/// The number of array elements of `use` along x and y (1 and 1 without an
/// array; saturated).
[[nodiscard]] std::pair<std::int64_t, std::int64_t> element_counts(const UseRec& use);

/// The offset of array element (i, j), counted from the first element, in
/// child coordinates.
[[nodiscard]] std::pair<std::int64_t, std::int64_t> element_offset(const UseRec& use, std::int64_t i, std::int64_t j);

}  // namespace hefesto::collab::diff_detail

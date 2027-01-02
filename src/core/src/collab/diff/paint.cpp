// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Paint XOR per written type (openspec/changes/m10-diff-collab design D6):
// removed = A \ B and added = B \ A on the canonical regions; triangles are
// compared as whole records (Q-COLLAB-23). Areas are exact: they are kept
// doubled so that a triangle's half unit stays an integer.
//
// Owner: DIFF.

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "diff_detail.hpp"
#include "hefesto/collab/regions/region.hpp"

namespace hefesto::collab::diff_detail {

namespace {

const TypePaint& paint_of(const std::map<std::string, TypePaint, std::less<>>& side, const std::string& type) {
  static const TypePaint kNone;
  const auto it = side.find(type);
  return it == side.end() ? kNone : it->second;
}

std::vector<Tri> tri_difference(const std::vector<Tri>& x, const std::vector<Tri>& y) {
  std::vector<Tri> out;
  std::set_difference(x.begin(), x.end(), y.begin(), y.end(), std::back_inserter(out));
  return out;
}

// Twice the area of rectangles and triangles; saturates instead of
// overflowing (the inputs are bounded by the rectangle limit and the
// checked grid).
std::int64_t twice_area(const std::vector<Box>& rects, const std::vector<Tri>& tris) {
  std::int64_t rect_area = 0;
  if (!regions::area(rects, rect_area) || __builtin_mul_overflow(rect_area, 2, &rect_area)) {
    return INT64_MAX;
  }
  for (const Tri& tri : tris) {
    std::int64_t w = 0;
    std::int64_t h = 0;
    std::int64_t a = 0;
    if (__builtin_sub_overflow(tri.box.r, tri.box.l, &w) || __builtin_sub_overflow(tri.box.t, tri.box.b, &h) ||
        __builtin_mul_overflow(w, h, &a) ||
        __builtin_add_overflow(rect_area, a, &rect_area)) {
      return INT64_MAX;
    }
  }
  return rect_area;
}

/// The differences of one type; nullopt without any.
std::optional<PaintDiff> diff_type(const std::string& type, const PaintByType& a, const PaintByType& b) {
  const TypePaint& pa = paint_of(a, type);
  const TypePaint& pb = paint_of(b, type);
  PaintDiff d;
  d.type = type;
  d.removed = regions::subtract(pa.rects, pb.rects);
  d.added = regions::subtract(pb.rects, pa.rects);
  d.removed_tris = tri_difference(pa.tris, pb.tris);
  d.added_tris = tri_difference(pb.tris, pa.tris);
  if (d.removed.empty() && d.added.empty() && d.removed_tris.empty() && d.added_tris.empty()) {
    return std::nullopt;
  }
  d.added_area2 = twice_area(d.added, d.added_tris);
  d.removed_area2 = twice_area(d.removed, d.removed_tris);
  return d;
}

}  // namespace

std::vector<PaintDiff> diff_paint(const PaintByType& a, const PaintByType& b) {
  std::set<std::string, std::less<>> types;
  for (const auto& [type, paint] : a) {
    types.insert(type);
  }
  for (const auto& [type, paint] : b) {
    types.insert(type);
  }
  std::vector<PaintDiff> out;
  types.erase(std::string{kCheckPaint});
  for (const std::string& type : types) {
    if (auto d = diff_type(type, a, b)) {
      out.push_back(std::move(*d));
    }
  }
  return out;
}

void diff_checkpaint(const PaintByType& a, const PaintByType& b, std::vector<MetadataDiff>& out) {
  const auto d = diff_type(std::string{kCheckPaint}, a, b);
  if (d && d->added_area2 > 0) {
    out.push_back(MetadataDiff{"checkpaint added", "0", half_text(d->added_area2)});
  }
  if (d && d->removed_area2 > 0) {
    out.push_back(MetadataDiff{"checkpaint removed", half_text(d->removed_area2), "0"});
  }
}

}  // namespace hefesto::collab::diff_detail

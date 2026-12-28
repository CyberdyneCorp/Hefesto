// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The common grid and rescaling (openspec/changes/m10-diff-collab design D5).
//
// Owner: SNAPSHOT.

#include "hefesto/collab/snapshot/grid.hpp"

#include <cstdint>
#include <numeric>
#include <span>
#include <string>
#include <utility>

#include "hefesto/collab/codes.hpp"

namespace hefesto::collab {

namespace {

// Multiplies every scaled value by a factor, on a copy, and fails on the
// first overflow.
class Scaler {
 public:
  explicit Scaler(std::int64_t factor) : factor_(factor) {}

  [[nodiscard]] bool ok() const noexcept { return ok_; }

  void scale(std::int64_t& v) {
    std::int64_t out = 0;
    if (__builtin_mul_overflow(v, factor_, &out)) {
      ok_ = false;
      return;
    }
    v = out;
  }

  void scale(Box& box) {
    scale(box.l);
    scale(box.b);
    scale(box.r);
    scale(box.t);
  }

  void scale(TypePaint& paint) {
    for (Box& box : paint.rects) {
      scale(box);
    }
    for (Tri& tri : paint.tris) {
      scale(tri.box);
    }
  }

  void scale(UseRec& use) {
    scale(use.array[2]);  // xsep
    scale(use.array[5]);  // ysep
    scale(use.transform[2]);
    scale(use.transform[5]);
    scale(use.box);
  }

  void scale(LabelRec& label) {
    for (std::int64_t& v : label.rect) {
      scale(v);
    }
    scale(label.size);
    scale(label.offset_x);
    scale(label.offset_y);
  }

  void scale(Snapshot& s) {
    for (auto& [type, paint] : s.paint) {
      scale(paint);
    }
    for (UseRec& use : s.uses) {
      scale(use);
    }
    for (LabelRec& label : s.labels) {
      scale(label);
    }
    for (auto& [name, element] : s.elements) {
      for (std::int64_t& v : element.coords) {
        scale(v);
      }
    }
    for (auto& [key, property] : s.properties) {
      for (std::int64_t& v : property.numbers) {
        scale(v);
      }
    }
  }

 private:
  std::int64_t factor_;
  bool ok_ = true;
};

}  // namespace

diag::Outcome<Grid> common_grid(std::span<const Grid> grids) {
  Grid out = grids.empty() ? Grid{} : grids.front();
  for (const Grid& g : grids.subspan(grids.empty() ? 0 : 1)) {
    const std::int64_t num = std::gcd(out.num, g.num);
    const std::int64_t step = out.den / std::gcd(out.den, g.den);
    std::int64_t den = 0;
    if (__builtin_mul_overflow(step, g.den, &den)) {
      return diag::make(codes::kSnapOverflow, "The common grid of the compared sides overflows 64-bit coordinates");
    }
    out = Grid{num, den};
  }
  return out;
}

diag::Status rescale(Snapshot& snapshot, const Grid& target) {
  // factor = (num / den) / (target.num / target.den), an integer when
  // target comes from common_grid().
  std::int64_t top = 0;
  std::int64_t bottom = 0;
  if (__builtin_mul_overflow(snapshot.grid.num, target.den, &top) ||
      __builtin_mul_overflow(snapshot.grid.den, target.num, &bottom) || bottom == 0 || top % bottom != 0) {
    return diag::make(codes::kSnapOverflow,
                      "Cell " + snapshot.cell + " cannot be put on the common grid without overflow");
  }
  const std::int64_t factor = top / bottom;
  if (factor == 1) {
    snapshot.grid = target;
    return diag::Done{};
  }
  Snapshot copy = snapshot;
  Scaler scaler{factor};
  scaler.scale(copy);
  if (!scaler.ok()) {
    return diag::make(codes::kSnapOverflow, "Cell " + snapshot.cell + " overflows 64-bit coordinates on the common grid (factor " +
                                                std::to_string(factor) + ")");
  }
  copy.grid = target;
  snapshot = std::move(copy);
  return diag::Done{};
}

}  // namespace hefesto::collab

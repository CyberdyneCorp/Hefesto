// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SHELL (openspec/changes/m10-diff-collab design D11).

#include "hefesto/collab/cmd/comparison.hpp"

#include <deque>
#include <string>
#include <utility>

namespace hefesto::collab {

ComparisonSide comparison_side(const Side& side, const DiffOptions& options) {
  ComparisonSide out{side.label, side.cell, {}};
  if (side.empty) {
    return out;
  }
  out.cells.emplace(side.cell, side.top.text);
  if (options.scope == Scope::cell || !side.resolve) {
    return out;
  }
  std::deque<SideCell> queue{side.top};
  while (!queue.empty()) {
    const SideCell parent = std::move(queue.front());
    queue.pop_front();
    const SnapshotRead read = read_snapshot(parent.text, ReadOptions{side.cell, options.magic_compat, options.limits});
    for (const UseRec& use : read.snapshot.uses) {
      if (out.cells.size() >= options.limits.hier_cells) {
        return out;
      }
      if (out.cells.contains(use.child)) {
        continue;
      }
      if (auto child = side.resolve(parent.location, use)) {
        out.cells.emplace(use.child, child->text);
        queue.push_back(std::move(*child));
      }
    }
  }
  return out;
}

}  // namespace hefesto::collab

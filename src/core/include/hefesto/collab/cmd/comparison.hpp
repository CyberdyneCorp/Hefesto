// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the last `diff` leaves for the visual diff (capability
// hefesto-collaboration-and-diff "Visual diff"; Q-COLLAB-19;
// openspec/changes/m10-diff-collab design D11): the report and the cell
// files of both sides, which the shell reads into a read-only comparison
// session. Kept only when Session::keep_comparison is set.
//
// Owner: SHELL.

#pragma once

#include <map>
#include <string>

#include "hefesto/collab/diff/diff.hpp"
#include "hefesto/collab/report/report.hpp"

namespace hefesto::collab {

struct ComparisonSide {
  std::string label;  // the side as the user named it: `saved:inv`, `git:4f2a9c1:cells/inv.mag`
  std::string cell;   // the top cell
  std::map<std::string, std::string> cells;  // cell-file text by cell name; empty for the empty side
};

struct Comparison {
  Report report;
  ComparisonSide a;
  ComparisonSide b;
};

/// The cell files of `side` that `options.scope` covers: the top, and every
/// reachable child that is found for `hier` and `flat`, up to the limit of
/// cells in a diff.
[[nodiscard]] ComparisonSide comparison_side(const Side& side, const DiffOptions& options);

}  // namespace hefesto::collab

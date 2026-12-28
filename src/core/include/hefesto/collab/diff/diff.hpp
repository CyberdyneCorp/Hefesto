// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structural diff engine (capability hefesto-collaboration-and-diff
// "Structural layout diff", "Visual diff" regions, "Diff and merge input
// limits"; Q-COLLAB-1, -3..-6, -18, -21; openspec/changes/m10-diff-collab
// design D6, D14): paint XOR per written type on canonical regions, keyed
// comparisons with the rename pass and label multiplicity, metadata, the
// three scopes, and the difference regions in reading order.
//
// Sides are resolved elsewhere (cmd/ and the CLI): the engine sees cell-file
// text and, for `hier` and `flat`, a resolver that returns a child's text.
//
// Owner: DIFF.

#pragma once

#include <functional>
#include <optional>
#include <string>

#include "hefesto/collab/report/report.hpp"
#include "hefesto/collab/snapshot/snapshot.hpp"

namespace hefesto::collab {

/// One cell of a side: its text and where it lives (the folder its
/// children's relative paths start from; empty for in-memory cells).
struct SideCell {
  std::string text;
  std::string location;
};

/// Finds the child of `use` read from a parent at `parent_location`;
/// nullopt when it cannot be found (the child is then missing on that side).
using ChildResolver = std::function<std::optional<SideCell>(const std::string& parent_location, const UseRec& use)>;

/// A resolved side specifier (design D4).
struct Side {
  std::string label;  // for the report: the path, `saved:inv`, the loaded cell
  std::string cell;   // the top cell's name
  SideCell top;
  bool empty = false;  // `/dev/null`: nothing on this side
  ChildResolver resolve;
};

struct DiffOptions {
  Scope scope = Scope::cell;
  bool metadata = false;      // `-metadata`: list the metadata category
  bool magic_compat = true;   // the record scanner of read_snapshot()
  Limits limits;
};

/// True when the caller asked to stop (checked per cell and per type).
using CancelToken = std::function<bool()>;

/// The report of `a` against `b`; nullopt when cancelled (COLLAB-DIFF-004
/// is the caller's to report). Read problems are in report.diagnostics; a
/// grid overflow fails the whole diff with COLLAB-SNAP-003 in diagnostics
/// and no cells.
[[nodiscard]] std::optional<Report> diff(const Side& a, const Side& b, const DiffOptions& options,
                                         const CancelToken& cancelled = {});

/// The engine on two snapshots already on one grid (cell scope).
[[nodiscard]] CellReport diff_cells(const Snapshot& a, const Snapshot& b);

}  // namespace hefesto::collab

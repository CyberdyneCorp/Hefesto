// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The three-way merge of cell files (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", merge helper;
// Q-COLLAB-9..13; openspec/changes/m10-diff-collab design D4, D7):
//
//   1. the three sides are read as snapshots and put on their common grid;
//   2. a different `tech` line on any side, or no technology, merges
//      nothing: the result is ours' text, with one `technology` or
//      `no-technology` conflict (Q-COLLAB-12, -14);
//   3. paint is merged per plane of the technology (Q-COLLAB-9);
//   4. keyed records (instances, labels and ports, properties, elements)
//      key by key; metadata never conflicts (Q-COLLAB-11);
//   5. the result is built in a scratch session of the technology and
//      written by the cell writer with magic-compat ON (Q-COLLAB-13).
//
// Owner: MERGE.

#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/collab/snapshot/snapshot.hpp"
#include "hefesto/diag/outcome.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::collab {

/// What one side holds at a conflict (the sidecar's `ours`, `theirs` and
/// `base`): for paint, each type of the plane with the side's rectangles
/// inside the conflict box; for records, the record as cell-file text
/// (nullopt when the side has no such record); for `technology`, the
/// side's tech line.
struct ConflictSide {
  std::optional<std::string> record;
  std::map<std::string, std::vector<Box>, std::less<>> paint;
  /// The side's triangles that overlap the conflict box, whole.
  std::map<std::string, std::vector<Tri>, std::less<>> tris{};
  friend bool operator==(const ConflictSide&, const ConflictSide&) = default;
};

/// One conflict of a merge (the sidecar's `conflicts` entries, design D7).
struct Conflict {
  /// paint, instance, label, port, property, element, technology,
  /// no-technology
  std::string kind;
  std::string where;  // the plane for paint, the key for records, empty otherwise
  std::optional<Box> box;
  ConflictSide ours;
  ConflictSide theirs;
  ConflictSide base;
  friend bool operator==(const Conflict&, const Conflict&) = default;
};

struct MergeOptions {
  std::string cell;          // the cell name for messages and the sidecar
  bool magic_compat = true;  // the record scanner of read_snapshot()
  Limits limits;
};

struct MergeResult {
  std::string text;  // the merged cell file
  Grid scale;        // the common grid of the conflict boxes
  std::vector<Conflict> conflicts;
  std::vector<diag::Diagnostic> diagnostics;  // read warnings (skipped records)
};

/// Merges `ours` and `theirs` against `base` with the planes of `tech`
/// (nullptr: no technology was found, so nothing is merged). Fails, with
/// nothing to write, when a side cannot be read completely
/// (COLLAB-MERGE-004), the common grid overflows (COLLAB-SNAP-003) or the
/// result cannot be built (COLLAB-MERGE-003).
[[nodiscard]] diag::Outcome<MergeResult> merge3(std::string_view base, std::string_view ours,
                                                std::string_view theirs, const tech::Technology* tech,
                                                const MergeOptions& options);

/// The tech line of a cell file's text (empty when it has none or is not a
/// cell file); the merge helper looks the technology up by it.
[[nodiscard]] std::string tech_line_of(std::string_view mag_text);

}  // namespace hefesto::collab

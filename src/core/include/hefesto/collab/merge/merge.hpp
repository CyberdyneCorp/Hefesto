// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The three-way merge of cell files (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", merge helper;
// Q-COLLAB-9..14; openspec/changes/m10-diff-collab design D4, D7). Round R2
// (MERGE) lands it; until then merge3() answers CORE-NOTIMPL-016.
//
// Owner: MERGE.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/collab/snapshot/snapshot.hpp"
#include "hefesto/diag/outcome.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::collab {

/// One conflict of a merge (the sidecar's `conflicts` entries, design D7).
struct Conflict {
  std::string kind;   // paint, instance, label, property, element, technology, no-technology
  std::string where;  // the plane for paint, the key for records
  Box box;
};

struct MergeResult {
  std::string text;  // the merged cell file
  std::vector<Conflict> conflicts;
};

/// Merges `ours` and `theirs` against `base` with the planes of `tech`.
[[nodiscard]] diag::Outcome<MergeResult> merge3(std::string_view base, std::string_view ours,
                                                std::string_view theirs, const tech::Technology& tech,
                                                const Limits& limits);

}  // namespace hefesto::collab

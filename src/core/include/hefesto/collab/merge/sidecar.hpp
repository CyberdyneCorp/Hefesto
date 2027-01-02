// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The conflict sidecar of the merge helper (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", result; "Diff and
// merge input limits", sidecar read back; Q-COLLAB-10, -21;
// openspec/changes/m10-diff-collab design D7 step 6): `<file>.conflicts.json`,
// schema 1, written beside the merged file when the merge has conflicts and
// read back by the conflict resolver.
//
//   {
//     "schema": 1,
//     "cell": "<cell>",
//     "scale": [num, den],             // the grid of every box: num/den lambda
//     "conflicts": [
//       { "kind": "paint", "plane": "<plane>", "box": [l, b, r, t],
//         "ours": {"<type>": [[l, b, r, t], ...]}, "theirs": {...}, "base": {...} },
//         // a triangle is [l, b, r, t, "nw|sw|se|ne"], after the type's rectangles
//       { "kind": "instance|label|port|property|element", "key": "<key>",
//         "box": [l, b, r, t],         // instances and labels only
//         "ours": "<record text>" | null, "theirs": ..., "base": ... },
//       { "kind": "technology|no-technology", "key": "<technology>",   // key may be absent
//         "ours": "<tech line>", "theirs": ..., "base": ... }
//     ]
//   }
//
// Two-space indentation, LF, keys in this order: byte-identical for equal
// conflicts on every platform.
//
// Owner: MERGE.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/collab/snapshot/snapshot.hpp"
#include "hefesto/diag/outcome.hpp"

namespace hefesto::collab {

struct Sidecar {
  std::string cell;
  Grid scale;
  std::vector<Conflict> conflicts;
  friend bool operator==(const Sidecar&, const Sidecar&) = default;
};

/// The sidecar's file name for the merged file `file`.
[[nodiscard]] std::string sidecar_path(std::string_view file);

/// The sidecar text (schema 1).
[[nodiscard]] std::string to_sidecar_json(const Sidecar& sidecar);

/// Reads a sidecar back. Text larger than `limits.sidecar_bytes` is not
/// read (COLLAB-LIMIT-005); anything that is not schema 1 fails with
/// COLLAB-MERGE-007.
[[nodiscard]] diag::Outcome<Sidecar> parse_sidecar(std::string_view text, const Limits& limits);

/// The standard-error line of one conflict: `<file>: conflict <kind>
/// [<where>] [at (l,b)-(r,t)]`.
[[nodiscard]] std::string conflict_line(std::string_view file, const Conflict& conflict);

}  // namespace hefesto::collab

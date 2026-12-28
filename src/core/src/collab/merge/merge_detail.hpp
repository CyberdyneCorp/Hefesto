// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to the merge (openspec/changes/m10-diff-collab design D7): the
// per-plane paint merge (paint_merge.cpp), the keyed-record merge
// (records_merge.cpp) and the result writer (result_writer.cpp) that
// merge3() (merge.cpp) assembles.
//
// Owner: MERGE.

#pragma once

#include <string>
#include <vector>

#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/collab/snapshot/snapshot.hpp"
#include "hefesto/diag/outcome.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::collab::merge_detail {

/// The three sides of a merge on one grid.
struct Sides {
  const Snapshot& base;
  const Snapshot& ours;
  const Snapshot& theirs;
};

/// Design D7 step 3: the merged paint of every type into `result.paint`,
/// and one conflict per connected component of each plane's conflict
/// region (Q-COLLAB-9). Types the technology does not know are a plane of
/// their own, named after the type.
void merge_paint(const Sides& sides, const tech::Technology& tech, Snapshot& result,
                 std::vector<Conflict>& conflicts);

/// Design D7 step 4: instances, labels and ports, properties and elements
/// key by key, and the metadata of Q-COLLAB-11 (cell timestamp, the use
/// blocks' timestamp, box and path).
void merge_records(const Sides& sides, Snapshot& result, std::vector<Conflict>& conflicts);

/// `snapshot` as cell-file text in the reader's grammar (the input of the
/// scratch session; also the record text of keyed conflicts).
[[nodiscard]] std::string snapshot_text(const Snapshot& snapshot);
[[nodiscard]] std::string use_text(const UseRec& use);
[[nodiscard]] std::string label_text(const LabelRec& label);
[[nodiscard]] std::string property_text(const std::string& key, const PropertyRec& property);
[[nodiscard]] std::string element_text(const std::string& name, const ElementRec& element);

/// Design D7 step 5: `snapshot` read into a scratch session of `tech` and
/// written by the cell writer with magic-compat ON; COLLAB-MERGE-003 when
/// the scratch session cannot read it completely.
[[nodiscard]] diag::Outcome<std::string> write_result(const Snapshot& snapshot, const tech::Technology& tech);

}  // namespace hefesto::collab::merge_detail

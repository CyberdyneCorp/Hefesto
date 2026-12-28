// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: MERGE (openspec/changes/m10-diff-collab design D7). Scaffold stub:
// round R2 replaces it.

#include "hefesto/collab/merge/merge.hpp"

#include <string_view>

#include "hefesto/collab/not_implemented.hpp"

namespace hefesto::collab {

diag::Outcome<MergeResult> merge3(std::string_view /*base*/, std::string_view /*ours*/, std::string_view /*theirs*/,
                                  const tech::Technology& /*tech*/, const Limits& /*limits*/) {
  return not_implemented("three-way merge (m10-diff-collab MERGE, round R2)");
}

}  // namespace hefesto::collab

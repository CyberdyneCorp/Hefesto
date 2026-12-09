// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structural items as run evaluators (capability tapeout-signoff-checklist
// "Sign-off run isolation and execution"; openspec/changes/m13-tapeout-signoff
// design D4, D5, Q-TAPEOUT-58).
//
// add_structure_evaluators registers an evaluator for each structural item
// kind (top-cell, top-name, units-origin, boundary, cell-names, zero-area,
// off-grid, seal-ring, fill). The evaluators share one structure table per
// run: the first of them in a run scans the request's input once (through
// RunContext::files, gzip inflated), and the others read the same table. A
// scan failure fails the top-cell item with the scan's diagnostic and leaves
// the other structural items `not-run`. PDK library names come from
// `<pdk_root>/<variant>/libs.ref/` when it can be listed. A provider-backed
// evaluator registered later for seal-ring or fill (PROVIDERS) replaces the
// record-based one.
//
// Owner: STRUCT (design D3).

#pragma once

#include <memory>
#include <optional>
#include <string>

#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/tapeout/signoff/structure/items.hpp"

namespace hefesto::tapeout::signoff::structure {

/// The structural item kinds, in default order.
inline constexpr std::string_view kStructureItems[] = {"top-cell",  "top-name", "units-origin",
                                                       "boundary",  "cell-names", "zero-area",
                                                       "off-grid",  "seal-ring", "fill"};

/// The structural pass of one run, shared by every evaluator that reads the
/// structure table (the structural items, the layer item and the
/// record-based providers): the first reader in a run scans the input once.
class StructurePass {
 public:
  /// The table of `item`'s run, scanned on first use.
  [[nodiscard]] const diag::Outcome<StructureTable>& table(ItemContext& item);
  /// The run inputs the table does not hold (valid after table()).
  [[nodiscard]] const StructureInputs& inputs() const noexcept { return inputs_; }

 private:
  std::string run_id_;
  std::string input_;
  std::optional<diag::Outcome<StructureTable>> table_;
  StructureInputs inputs_;
};

/// Registers the structural evaluators in `context.evaluators`; returns the
/// pass they share, for the other evaluators that read the table.
std::shared_ptr<StructurePass> add_structure_evaluators(RunContext& context);

/// The item `id` of the structural pass on `table` (one of kStructureItems).
[[nodiscard]] ItemResult evaluate_structure_item(std::string_view id, const StructureTable& table,
                                                 const ChecklistProfile& profile, const StructureInputs& inputs);

}  // namespace hefesto::tapeout::signoff::structure

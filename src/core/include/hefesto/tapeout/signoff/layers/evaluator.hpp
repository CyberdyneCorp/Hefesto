// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The layer item and the export-dependent findings as run evaluators
// (capability tapeout-signoff-checklist "Layer-map sanity",
// "Export-dependent findings", "Checklist profiles"; design D9,
// Q-TAPEOUT-59, -60).
//
// - load_pdk_layers reads `<pdk_root>/<variant>/<lyp_path_for()>`.
// - add_layer_evaluator registers `layers`: the structure table of the
//   shared pass, the `.lyp` list with the profile's additions and forbidden
//   entries, then the dropped-type finding. Without the `.lyp` the item is
//   `not-run` naming the path (TAPEOUT-SIGNOFF-210).
// - add_export_findings wraps the `cell-names` evaluator with the
//   renamed-name finding.
// - append_finding adds a finding's messages to an item: a `warning`
//   finding turns a passing item into `warning` (Q-TAPEOUT-190).
//
// Owner: LAYERS.

#pragma once

#include <memory>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/layers/layers.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"

namespace hefesto::tapeout::signoff {

namespace structure {
class StructurePass;
}  // namespace structure

/// The `.lyp` of the request's PDK: the path looked at and its entries.
struct PdkLayers {
  platform::Path path;
  diag::Outcome<std::vector<LypEntry>> entries;
};

[[nodiscard]] PdkLayers load_pdk_layers(platform::FileSystem& files, const RunRequest& request);

/// The export context of an item (Q-TAPEOUT-59): the same-session export
/// whose output hash equals the input hash, and the caller's dropped types.
[[nodiscard]] ExportContext export_context_for(const ItemContext& item);

/// Adds `finding`'s messages to `outcome` (a warning makes a pass a warning).
void append_finding(ItemOutcome& outcome, const ItemResult& finding);

void add_layer_evaluator(RunContext& context, std::shared_ptr<structure::StructurePass> pass);
void add_export_findings(RunContext& context);

}  // namespace hefesto::tapeout::signoff

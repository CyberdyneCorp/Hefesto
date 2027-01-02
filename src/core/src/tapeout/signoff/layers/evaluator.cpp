// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The layer item and the export-dependent findings as run evaluators (see
// hefesto/tapeout/signoff/layers/evaluator.hpp).
//
// Owner: LAYERS.

#include "hefesto/tapeout/signoff/layers/evaluator.hpp"

#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/signoff/structure/evaluators.hpp"
#include "tapeout/signoff/layers/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

ItemOutcome not_run(std::string code, std::string text) {
  ItemOutcome outcome;
  outcome.result = Result::not_run;
  outcome.messages.push_back(Message{std::move(code), std::move(text), std::nullopt});
  return outcome;
}

ItemOutcome outcome_of(ItemResult r) {
  ItemOutcome o;
  o.result = r.result;
  o.messages = std::move(r.messages);
  o.markers = std::move(r.markers);
  o.unlisted_markers = r.unlisted_markers;
  o.fingerprint = std::move(r.fingerprint);
  return o;
}

ItemOutcome evaluate_layers(ItemContext& item, structure::StructurePass& pass) {
  const auto& table = pass.table(item);
  if (!table.ok()) {
    return not_run(table.error().code, "not run: the structural pass failed: " + table.error().text);
  }
  PdkLayers lyp = load_pdk_layers(item.context.files, item.request);
  if (!lyp.entries.ok()) {
    return not_run(std::string{layers_codes::kLypMissing},
                   "not run: layer list " + lyp.path.generic_string() + " not found (" + lyp.entries.error().text + ")");
  }
  ItemOutcome outcome = outcome_of(check_layers(table.value(), resolve_layer_lists(lyp.entries.value(),
                                                                                    item.request.profile.layers)));
  outcome.fingerprint.set("file:lyp", lyp.path.generic_string());
  append_finding(outcome, export_findings(export_context_for(item)).front());
  return outcome;
}

}  // namespace

PdkLayers load_pdk_layers(platform::FileSystem& files, const RunRequest& request) {
  const auto relative = lyp_path_for(request.profile.pdk.family, request.pdk.variant);
  if (!relative) {
    return PdkLayers{platform::Path{}, diag::make(layers_codes::kLypMissing, "no .lyp is known for PDK family " +
                                                                                 request.profile.pdk.family)};
  }
  const platform::Path path = request.pdk_root / request.pdk.variant / *relative;
  auto source = gds::open_source(files, path);
  if (!source.ok()) {
    return PdkLayers{path, source.error()};
  }
  return PdkLayers{path, read_lyp_entries(*source.value())};
}

ExportContext export_context_for(const ItemContext& item) {
  ExportContext context;
  for (const ExportRecord& record : item.context.export_records) {
    if (record.output_sha256 == item.run.key.input_sha256) {
      context.export_record = &record;  // the newest one
    }
  }
  if (item.context.dropped_types) {
    context.top_cell_loaded = true;
    context.dropped_types = *item.context.dropped_types;
  }
  return context;
}

void append_finding(ItemOutcome& outcome, const ItemResult& finding) {
  outcome.messages.insert(outcome.messages.end(), finding.messages.begin(), finding.messages.end());
  if (finding.result == Result::warning && outcome.result == Result::pass) {
    outcome.result = Result::warning;
  }
}

void add_layer_evaluator(RunContext& context, std::shared_ptr<structure::StructurePass> pass) {
  context.evaluators["layers"] = [pass = std::move(pass)](ItemContext& item) { return evaluate_layers(item, *pass); };
}

void add_export_findings(RunContext& context) {
  auto it = context.evaluators.find("cell-names");
  if (it == context.evaluators.end() || !it->second) {
    return;
  }
  context.evaluators["cell-names"] = [inner = it->second](ItemContext& item) {
    ItemOutcome outcome = inner(item);
    if (outcome.result != Result::not_run) {
      append_finding(outcome, export_findings(export_context_for(item))[1]);
    }
    return outcome;
  };
}

}  // namespace hefesto::tapeout::signoff

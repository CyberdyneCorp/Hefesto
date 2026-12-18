// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structural items as run evaluators (see
// hefesto/tapeout/signoff/structure/evaluators.hpp).
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D4, D5).

#include "hefesto/tapeout/signoff/structure/evaluators.hpp"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/signoff/layers/evaluator.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

std::vector<std::string> library_names(platform::FileSystem& files, const RunRequest& request) {
  std::vector<std::string> names;
  if (request.pdk_root.empty()) {
    return names;
  }
  auto listed = files.list(request.pdk_root / request.pdk.variant / "libs.ref");
  if (listed.ok()) {
    for (const platform::Path& p : listed.value()) {
      names.push_back(p.filename().string());
    }
  }
  return names;
}

// The boundary layer named by the profile, resolved through the PDK's
// `.lyp` when it is readable (else boundary_layer_for's built-in names).
std::optional<LayerPair> lyp_boundary(platform::FileSystem& files, const RunRequest& request) {
  const std::string& name = request.profile.layers.boundary;
  if (name.empty() || parse_layer_pair(name) || request.pdk_root.empty()) {
    return std::nullopt;
  }
  const PdkLayers lyp = load_pdk_layers(files, request);
  if (!lyp.entries.ok()) {
    return std::nullopt;
  }
  const auto found = resolve_layer_text(name, lyp.entries.value());
  if (found.empty()) {
    return std::nullopt;
  }
  const signoff::LayerPair pair = found.front().pair;
  return LayerPair{static_cast<std::uint64_t>(pair.layer), static_cast<std::uint64_t>(pair.datatype)};
}

StructureInputs inputs_of(platform::FileSystem& files, const RunRequest& request) {
  StructureInputs inputs;
  inputs.file_stem = file_stem(request.input.string());
  inputs.slot = request.slot;
  inputs.pdk_libraries = library_names(files, request);
  inputs.boundary_layer = lyp_boundary(files, request);
  return inputs;
}

diag::Outcome<StructureTable> scan(platform::FileSystem& files, const RunRequest& request,
                                   const StructureInputs& inputs) {
  auto source = gds::open_streaming_source(files, request.input);
  if (!source.ok()) {
    return source.error();
  }
  return build_structure_table(*source.value(), table_options_for(request.profile, inputs));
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

ItemOutcome scan_failed(std::string_view id, const diag::Diagnostic& error) {
  ItemOutcome o;
  o.result = id == "top-cell" ? Result::fail : Result::not_run;
  o.messages.push_back(Message{error.code, error.text, std::nullopt});
  return o;
}

}  // namespace

const diag::Outcome<StructureTable>& StructurePass::table(ItemContext& item) {
  if (!table_ || run_id_ != item.run.run_id || input_ != item.request.input.string()) {
    run_id_ = item.run.run_id;
    input_ = item.request.input.string();
    inputs_ = inputs_of(item.context.files, item.request);
    table_ = scan(item.context.files, item.request, inputs_);
  }
  return *table_;
}

ItemResult evaluate_structure_item(std::string_view id, const StructureTable& table, const ChecklistProfile& profile,
                                   const StructureInputs& inputs) {
  if (id == "top-cell") {
    return check_top_cell(table, profile);
  }
  if (id == "top-name") {
    return check_top_name(table, profile, inputs);
  }
  if (id == "units-origin") {
    return check_units_origin(table, profile);
  }
  if (id == "boundary") {
    return check_boundary(table, profile, inputs);
  }
  if (id == "cell-names") {
    return check_cell_names(table, profile, inputs);
  }
  if (id == "zero-area") {
    return check_zero_area(table, profile);
  }
  if (id == "off-grid") {
    return check_off_grid(table, profile);
  }
  if (id == "seal-ring") {
    return check_seal_ring_presence(table, profile);
  }
  if (id == "fill") {
    return check_fill_presence(table, profile);
  }
  ItemResult r;
  r.id = std::string(id);
  return r;
}

std::shared_ptr<StructurePass> add_structure_evaluators(RunContext& context) {
  auto pass = std::make_shared<StructurePass>();
  for (const std::string_view id : kStructureItems) {
    context.evaluators[std::string(id)] = [pass, id](ItemContext& item) {
      const auto& table = pass->table(item);
      if (!table.ok()) {
        return scan_failed(id, table.error());
      }
      ItemOutcome outcome = outcome_of(evaluate_structure_item(id, table.value(), item.request.profile, pass->inputs()));
      if (id == "top-cell" && table.value().tops.size() == 1) {
        outcome.top = table.value().structures[table.value().tops.front()].name;
      }
      return outcome;
    };
  }
  return pass;
}

}  // namespace hefesto::tapeout::signoff::structure

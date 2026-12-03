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

namespace hefesto::tapeout::signoff::structure {

namespace {

/// The table of the current run, built once.
struct SharedTable {
  std::string run_id;
  std::string input;
  std::optional<diag::Outcome<StructureTable>> table;
  StructureInputs inputs;
};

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

StructureInputs inputs_of(platform::FileSystem& files, const RunRequest& request) {
  StructureInputs inputs;
  inputs.file_stem = file_stem(request.input.string());
  inputs.slot = request.slot;
  inputs.pdk_libraries = library_names(files, request);
  return inputs;
}

diag::Outcome<StructureTable> scan(platform::FileSystem& files, const RunRequest& request,
                                   const StructureInputs& inputs) {
  auto source = gds::open_source(files, request.input);
  if (!source.ok()) {
    return source.error();
  }
  return build_structure_table(*source.value(), table_options_for(request.profile, inputs));
}

const SharedTable& table_for(SharedTable& shared, ItemContext& item) {
  if (!shared.table || shared.run_id != item.run.run_id || shared.input != item.request.input.string()) {
    shared.run_id = item.run.run_id;
    shared.input = item.request.input.string();
    shared.inputs = inputs_of(item.context.files, item.request);
    shared.table = scan(item.context.files, item.request, shared.inputs);
  }
  return shared;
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

void add_structure_evaluators(RunContext& context) {
  auto shared = std::make_shared<SharedTable>();
  for (const std::string_view id : kStructureItems) {
    context.evaluators[std::string(id)] = [shared, id](ItemContext& item) {
      const SharedTable& s = table_for(*shared, item);
      if (!s.table->ok()) {
        return scan_failed(id, s.table->error());
      }
      return outcome_of(evaluate_structure_item(id, s.table->value(), item.request.profile, s.inputs));
    };
  }
}

}  // namespace hefesto::tapeout::signoff::structure

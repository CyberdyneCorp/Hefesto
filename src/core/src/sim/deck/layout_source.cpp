// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The layout backend of the `layout <cell>` source (M9 R5, task 13.4;
// design D4): the only file of sim/deck that reads the layout. It calls
//   - extract::ensure_extracted (unless the testbench reuses the
//     extraction), never `extract all`;
//   - extract::ensure_extracted gets DeckContext::extraction's subtree
//     loader, clock and variables (M9 R5 fix pass);
//   - extresist::run_cell in mode rc, when the root or a subcell with ports
//     (the cells it writes one for) has a `.ext` file and no `.res.ext`
//     file, or an older one ("Parasitic modes"),
//     with the Magic default options for this run only;
//   - netlist::spice::render_with_map with the simulation settings passed
//     by value (the user's `ext2spice` settings are not changed);
//   - sim::node_name at each net's point (the map's layout names), on the
//     net's `.ext` layer, or for the rnodes of a net `extresist` killed on
//     the paint that reaches the other rnodes (M9 R7);
//   - sim::segment_sizes for the `.res.ext` resistors of the DUT (M9 R7,
//     SIMLAYOUT): the overlay keeps no resistor geometry and the netlist
//     text stays Magic's (no `w=`), so the width is measured on the layout.
//
// Owner: SIMDECK.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/extract/command/run.hpp"
#include "hefesto/extresist/command/command.hpp"
#include "hefesto/extresist/command/session.hpp"
#include "hefesto/netlist/name_map.hpp"
#include "hefesto/netlist/spice/spice.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/probe/probe.hpp"
#include "hefesto/tech/technology.hpp"
#include "sim/deck/layout_dut.hpp"

namespace hefesto::sim::deck {

namespace {

/// The definitions of `root`'s tree, each once.
std::vector<const db::CellDef*> tree_of(const db::CellDef& root) {
  std::vector<const db::CellDef*> out{&root};
  std::set<const db::CellDef*> seen{&root};
  for (std::size_t i = 0; i < out.size(); ++i) {
    for (const auto& use : out[i]->uses()) {
      if (use && use->def != nullptr && seen.insert(use->def).second) {
        out.push_back(use->def);
      }
    }
  }
  return out;
}

/// The directories a cell's `.ext` and `.res.ext` files are looked for in:
/// the netlister's search path, `extract path`, the cell's directory and
/// the current directory.
std::vector<std::string> directories(const editor::EditorState& editor, const LayoutRequest& request,
                                     const db::CellDef& def) {
  std::vector<std::string> out = request.settings.search_path;
  if (editor.extract.options.path) {
    out.push_back(*editor.extract.options.path);
  }
  if (!def.file_path().empty()) {
    out.push_back(def.file_path().parent_path().generic_string());
  }
  out.emplace_back(".");
  return out;
}

std::optional<std::filesystem::file_time_type> first_time(platform::FileSystem& files,
                                                          const std::vector<std::string>& dirs,
                                                          const std::string& file) {
  for (const std::string& dir : dirs) {
    const platform::Path path{(std::filesystem::path{dir} / file).generic_string()};
    if (files.exists(path)) {
      return files.modified_time(path).value_or(std::filesystem::file_time_type::min());
    }
  }
  return std::nullopt;
}

bool has_ports(const db::CellDef& def) {
  return std::any_of(def.labels().begin(), def.labels().end(), [](const db::Label& l) { return l.is_port(); });
}

/// "Parasitic modes": a cell `extresist` writes a `.res.ext` file for has a
/// `.ext` file and no `.res.ext` file, or an older one. With Magic's default
/// options (no `blackbox`) `extresist` writes one for the root and for each
/// subcell with ports (resSubcircuitFunc), so the other cells never get one
/// and are not looked at (fix pass, review of PR #155: they made every
/// preparation run `extresist` again).
bool resistance_stale(editor::EditorState& editor, platform::FileSystem& files, const LayoutRequest& request,
                      const db::CellDef& root) {
  for (const db::CellDef* def : tree_of(root)) {
    if (def != &root && !has_ports(*def)) {
      continue;
    }
    const std::vector<std::string> dirs = directories(editor, request, *def);
    const auto ext = first_time(files, dirs, def->name() + ".ext");
    if (!ext) {
      continue;
    }
    const auto res = first_time(files, dirs, def->name() + ".res.ext");
    if (!res || *res < *ext) {
      return true;
    }
  }
  return false;
}

/// `base`: the extraction request of DeckContext::extraction (the subtree
/// loader, the session clock and variables), or nullptr.
diag::Status bring_up_to_date(editor::EditorState& editor, platform::FileSystem& files, const LayoutRequest& request,
                              const extract::RunRequest* extraction) {
  if (!request.reuse) {
    extract::RunRequest base = extraction != nullptr ? *extraction : extract::RunRequest{};
    base.files = &files;
    auto report = extract::ensure_extracted(editor, request.cell, nullptr, std::move(base));
    if (!report.ok()) {
      return report.error();
    }
  }
  if (request.mode != ParasiticMode::rc) {
    return diag::Done{};
  }
  const db::CellDef* root = editor.cells.find(request.cell);
  if (root == nullptr || !resistance_stale(editor, files, request, *root)) {
    return diag::Done{};
  }
  extresist::ResistRun run;
  run.magic_compat = request.magic_compat;
  run.files = &files;
  const cmd::CommandResult result = extresist::run_cell(editor, request.cell, run, extresist::ResistOptions{}, nullptr);
  if (!result.ok()) {
    return result.diagnostics.empty() ? diag::make("SIM-DECK-021", "resistance extraction of " + request.cell + " failed")
                                      : result.diagnostics.back();
  }
  return diag::Done{};
}

/// render_with_map (MAPS, task 11.1) and its map as SIMDECK reads it.
diag::Outcome<DutNetlist> render_dut(editor::EditorState& editor, platform::FileSystem& files,
                                     const LayoutRequest& request) {
  auto rendered = netlist::spice::render_with_map(editor, files, request.cell, request.settings);
  if (!rendered.ok()) {
    return rendered.error();
  }
  DutNetlist out;
  out.text = std::move(rendered.value().text);
  for (const netlist::NetEntry& entry : rendered.value().names.nets) {
    DutNet net{entry.hier_path, entry.netlist_name, std::nullopt, {}};
    if (const netlist::LayoutPoint* at = entry.layout()) {
      net.point = LayoutPoint{at->use_path, at->point};
      net.type = at->type;
    }
    out.nets.push_back(std::move(net));
  }
  for (const netlist::ResistorEntry& r : rendered.value().names.resistors) {
    out.resistors.push_back(DutResistor{r.hier_path, r.netlist_name, r.node1, r.node2});
  }
  return out;
}

/// µm per internal unit (as the `measure` command converts).
double microns_per_unit(const editor::EditorState& editor) {
  std::int64_t scale = editor.grid.lambda;
  std::int64_t expander = editor.grid.internal;
  if (const auto& cif = editor.technology->cif_output_grid()) {
    scale *= cif->scale_factor;
    expander *= cif->expander;
  }
  return expander == 0 ? 0.0 : static_cast<double>(scale) / static_cast<double>(expander) / 100.0;
}

LayoutSelection selection_of(const editor::EditorState& editor, bool compat, std::string_view cell,
                             const LayoutPoint& point, const NodeHint& hint) {
  LayoutSelection selection;
  selection.root = editor.cells.find(cell);
  selection.point = point;
  selection.naming = NodeNaming{editor.technology.get(), editor.extract.current.get(), true, compat};
  selection.type = hint.type;
  selection.also_on = hint.also_on;
  return selection;
}

}  // namespace

LayoutBackend layout_backend(const DeckContext& context) {
  editor::EditorState* editor = context.editor;
  platform::FileSystem* files = context.files;
  const bool compat = context.magic_compat;
  std::shared_ptr<const extract::RunRequest> extraction = context.extraction;
  LayoutBackend backend;
  backend.netlist = [editor, files, extraction](const LayoutRequest& request) -> diag::Outcome<DutNetlist> {
    if (diag::Status ready = bring_up_to_date(*editor, *files, request, extraction.get()); !ready.ok()) {
      return ready.error();
    }
    return render_dut(*editor, *files, request);
  };
  backend.layout_name = [editor, compat](std::string_view cell, const LayoutPoint& point,
                                         const NodeHint& hint) -> diag::Outcome<std::string> {
    return node_name(selection_of(*editor, compat, cell, point, hint));
  };
  backend.segments = [editor, compat](std::string_view cell, const LayoutPoint& point, const NodeHint& hint,
                                      const std::vector<SegmentEnds>& ends) {
    return segment_sizes(selection_of(*editor, compat, cell, point, hint), ends, microns_per_unit(*editor));
  };
  return backend;
}

}  // namespace hefesto::sim::deck

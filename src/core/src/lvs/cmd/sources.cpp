// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The layout and schematic sources of an LVS run (lvs-command "Execution
// model", "Headless LVS", "Layout object references in structured
// results"; openspec/changes/m9-lvs-simulation design.md D4, D16, Q-LVS-32,
// Q-LVS-33 (a)).
//
// - Layout: extract::ensure_extracted (stale or missing cells and their
//   parents, never `extract all`; a `.ext` of another technology or style is
//   stale), then netlist::spice::render_with_map with the `lvs` preset
//   applied to a copy of the settings it is given (the session's ext2spice
//   settings are never changed). The text is read from memory; the name map
//   stays with the circuit.
// - Schematic: a `.sch` file netlisted in memory in LVS mode through
//   schem::netlist; its name map stays with the circuit.
// - References: the layout place of a net, device or pin of a layout side,
//   from its name map (top-level entries; see design "As landed (MAPS, LVS
//   sources; M9 R5)").
//
// Owner: LVSCMD (implementation team of the LVS clean room, design D2), in
// M9 R5 written by MAPS.

#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/extract/command/run.hpp"
#include "hefesto/lvs/cmd/codes.hpp"
#include "hefesto/lvs/cmd/commands.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "hefesto/netlist/name_map.hpp"
#include "hefesto/netlist/spice/spice.hpp"
#include "hefesto/schem/file/save.hpp"
#include "hefesto/schem/lib/symbol_cache.hpp"
#include "hefesto/schem/net/netlist.hpp"

namespace hefesto::lvs {

namespace {

bool iequal(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
         });
}

// The top-level entry named `name` (SPICE names compare without case when
// no exact entry exists).
template <typename Entry>
const Entry* top_entry(const std::vector<Entry>& entries, const Entry* exact, std::string_view name) {
  if (exact != nullptr) {
    return exact;
  }
  for (const Entry& e : entries) {
    if (e.hier_path.empty() && iequal(e.netlist_name, name)) {
      return &e;
    }
  }
  return nullptr;
}

std::optional<ObjectReference> reference_of(const netlist::LayoutPoint* point, ObjectReference::Kind kind, int circuit,
                                            std::string_view name) {
  if (point == nullptr) {
    return std::nullopt;
  }
  ObjectReference ref;
  ref.kind = kind;
  ref.circuit = circuit;
  ref.name = std::string{name};
  ref.source = ObjectReference::Source::layout;
  ref.use_path = point->use_path;
  ref.point = point->point;
  return ref;
}

std::optional<ObjectReference> lookup(const netlist::NameMap& map, int circuit, ObjectReference::Kind kind,
                                      std::string_view name) {
  if (kind == ObjectReference::Kind::device) {
    const auto* entry = top_entry(map.devices, map.find_device(name), name);
    return reference_of(entry != nullptr ? entry->location() : nullptr, kind, circuit, name);
  }
  const auto* entry = top_entry(map.nets, map.find_net(name), name);
  return reference_of(entry != nullptr ? entry->layout() : nullptr, kind, circuit, name);
}

// The cell and every cell below it (iterative: a deep hierarchy cannot
// exhaust the stack).
void add_tree(const db::CellDef& root, std::set<std::string, std::less<>>& seen) {
  std::vector<const db::CellDef*> pending{&root};
  while (!pending.empty()) {
    const db::CellDef* def = pending.back();
    pending.pop_back();
    if (!seen.insert(def->name()).second) {
      continue;
    }
    for (const auto& use : def->uses()) {
      if (use && use->def != nullptr) {
        pending.push_back(use->def);
      }
    }
  }
}

}  // namespace

diag::Outcome<Circuit> layout_circuit(editor::EditorState& editor, std::string_view cell,
                                      const netlist::spice::SpiceSettings& settings) {
  platform::LocalFileSystem files;
  return layout_circuit(editor, files, cell, settings, extract::RunRequest{});
}

diag::Outcome<Circuit> layout_circuit(editor::EditorState& editor, platform::FileSystem& files, std::string_view cell,
                                      netlist::spice::SpiceSettings settings, extract::RunRequest base) {
  if (editor.cells.find(cell) == nullptr) {
    return diag::make(cmd_codes::kNetlist, "Cannot find layout cell " + std::string{cell});
  }
  base.files = &files;
  auto extracted = extract::ensure_extracted(editor, cell, nullptr, std::move(base));
  if (!extracted.ok()) {
    return diag::make(cmd_codes::kNetlist, "Cannot extract layout cell " + std::string{cell} + ": " +
                                               extracted.error().text);
  }
  auto rendered =
      netlist::spice::render_with_map(editor, files, cell, netlist::spice::SpiceSettings::lvs(std::move(settings)));
  if (!rendered.ok()) {
    return diag::make(cmd_codes::kNetlist,
                      "Cannot netlist layout cell " + std::string{cell} + ": " + rendered.error().text);
  }
  netlist::spice::RenderedNetlist out = std::move(rendered).value();
  Circuit circuit;
  circuit.source = Source{std::string{cell} + ".spice", std::move(out.text)};
  circuit.format = Format::spice;
  circuit.names = std::make_shared<const netlist::NameMap>(std::move(out.names));
  return circuit;
}

namespace {

// The LVS-mode netlist of `document` (in `folder`), in the session's
// environment when `scope` is set.
schem::NetlistResult lvs_netlist(editor::EditorState& editor, platform::FileSystem& files,
                                 const schem::Document& document, const platform::Path& folder,
                                 const compat::CompatSettings& compat, const schem::EnvironmentScope& scope) {
  schem::SymbolCache symbols;
  schem::NetlistOptions options;
  options.lvs_netlist = true;
  // schematic-simulation-integration "Schematic to layout cross-probing":
  // LVS netlist mode with option lvs_ignore on (an lvs_ignore=true instance
  // or wire is left out, =short shorts its pins).
  options.lvs_ignore = true;
  if (!scope) {
    const schem::NetlistEnvironment environment{symbols, editor.schem.search_path, files, nullptr, {}, 4};
    return schem::netlist(environment, document, options, compat);
  }
  schem::NetlistResult result;
  scope(symbols, folder, [&](const schem::NetlistEnvironment& environment) {
    result = schem::netlist(environment, document, options, compat);
  });
  return result;
}

}  // namespace

namespace {

constexpr std::string_view kSymbolNotFound = "Symbol not found: ";
constexpr std::size_t kListedSymbols = 8;

/// LVS-CMD-012 for the symbols the netlister could not find (SCHEM-LIB-003
/// `Symbol not found: <ref>`), at most kListedSymbols named; nullopt when
/// every symbol was found (M9 R10: a Magic-mode run without `schematic pdk`
/// netlisted the PDK devices away without a word).
std::optional<diag::Diagnostic> missing_symbols(const std::vector<diag::Diagnostic>& diagnostics,
                                                const platform::Path& path) {
  std::vector<std::string> names;
  for (const auto& d : diagnostics) {
    if (d.text.starts_with(kSymbolNotFound)) {
      std::string name = d.text.substr(kSymbolNotFound.size());
      if (std::find(names.begin(), names.end(), name) == names.end()) {
        names.push_back(std::move(name));
      }
    }
  }
  if (names.empty()) {
    return std::nullopt;
  }
  std::string text = "Schematic " + path.generic_string() + ": " + std::to_string(names.size()) +
                     (names.size() == 1 ? " symbol was" : " symbols were") + " not found (";
  for (std::size_t i = 0; i < names.size() && i < kListedSymbols; ++i) {
    text += (i == 0 ? "" : ", ") + names[i];
  }
  text += names.size() > kListedSymbols ? ", ...)" : ")";
  text += "; the LVS netlist leaves those instances out. Run `schematic pdk <variant>` to load the PDK's symbols.";
  return diag::make(cmd_codes::kMissingSymbols, std::move(text));
}

}  // namespace

diag::Outcome<Circuit> schematic_circuit(editor::EditorState& editor, platform::FileSystem& files,
                                         const platform::Path& path, const compat::CompatSettings& compat,
                                         const schem::EnvironmentScope& environment) {
  schem::ReadOptions read;
  read.xschem_compat = compat.xschem_compat;
  auto document = schem::load_document(files, path, read);
  if (!document.ok()) {
    return diag::make(cmd_codes::kNetlist,
                      "Cannot read schematic " + path.generic_string() + ": " + document.error().text);
  }
  schem::NetlistResult result = lvs_netlist(editor, files, document.value(), path.parent_path(), compat, environment);
  if (result.failed && !result.driver_check_only) {
    const std::string why = result.diagnostics.empty() ? std::string{"netlisting failed"} : result.diagnostics.front().text;
    return diag::make(cmd_codes::kNetlist, "Cannot netlist schematic " + path.generic_string() + ": " + why);
  }
  Circuit circuit;
  circuit.source = Source{path.generic_string(), std::move(result.text)};
  circuit.format = Format::spice;
  circuit.names = std::make_shared<const netlist::NameMap>(std::move(result.names));
  if (auto warning = missing_symbols(result.diagnostics, path)) {
    circuit.warnings.push_back(std::move(*warning));
  }
  return circuit;
}

std::vector<std::string> layout_tree_cells(const editor::EditorState& editor, std::string_view cell) {
  std::set<std::string, std::less<>> seen;
  if (const db::CellDef* def = editor.cells.find(cell); def != nullptr) {
    add_tree(*def, seen);
  }
  return {seen.begin(), seen.end()};
}

ReferenceResolver layout_references(std::shared_ptr<const netlist::NameMap> first,
                                    std::shared_ptr<const netlist::NameMap> second) {
  return [first = std::move(first), second = std::move(second)](
             int circuit, ObjectReference::Kind kind, std::string_view name) -> std::optional<ObjectReference> {
    const auto& map = circuit == 1 ? first : second;
    if (!map) {
      return std::nullopt;
    }
    return lookup(*map, circuit, kind, name);
  };
}

}  // namespace hefesto::lvs

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Macro export (hefesto/digital/export/export.hpp; digital-flow-mixed-signal
// "Export for top-level digital flows", "Verilog black-box module",
// "Pre-export pin checks"). Native: the package is the same with
// magic-compat ON and OFF except what gds write and lef write do themselves.
//
// Owner: MIXED.

#include "hefesto/digital/export/export.hpp"

#include <algorithm>
#include <map>
#include <set>

#include "hefesto/db/cell.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/place/place.hpp"
#include "hefesto/digital/supply/supply.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gds/write/write.hpp"
#include "hefesto/lef/write/write.hpp"
#include "hefesto/version.hpp"

#include "digital/export/bus.hpp"

namespace hefesto::digital::macro {

namespace {

using detail::Bus;
using detail::bus_bit;
using detail::contiguous;
using detail::is_supply;

std::string_view direction(db::PortClass c) noexcept {
  switch (c) {
    case db::PortClass::input:
      return "input";
    case db::PortClass::output:
      return "output";
    case db::PortClass::default_class:
    case db::PortClass::tristate:
    case db::PortClass::bidirectional:
    case db::PortClass::feedthrough:
      return "inout";
  }
  return "inout";
}

// The non-supply entries of the module in order of their lowest port index.
std::vector<std::string> signal_entries(const std::vector<Port>& ports) {
  std::map<std::string, Bus> buses = detail::signal_buses(ports);
  std::set<std::string> written;
  std::vector<std::string> out;
  for (const Port& p : ports) {
    if (is_supply(p.use)) {
      continue;
    }
    const auto bit = bus_bit(p.name);
    if (!bit) {
      out.push_back(std::string{direction(p.port_class)} + " " + p.name);
      continue;
    }
    const Bus& bus = buses[bit->first];
    if (!contiguous(bus)) {
      out.push_back(std::string{direction(p.port_class)} + " \\" + p.name + " ");
      continue;
    }
    if (written.insert(bit->first).second) {
      const auto [msb, lsb] = detail::bus_range(bus);
      out.push_back(std::string{direction(p.port_class)} + " [" + std::to_string(msb) + ":" + std::to_string(lsb) +
                    "] " + bit->first);
    }
  }
  return out;
}

diag::Diagnostic finding(std::string_view code, std::string text) {
  diag::Diagnostic d = diag::make(code, std::move(text));
  if (code == codes::kPreExportWarning) {
    d.severity = diag::Severity::warning;
  }
  return d;
}

std::string microns(db::Coord coord, const PlacementGrid& grid) {
  // coord * num / den nanometres, printed in microns with up to six decimals.
  const long double nm = static_cast<long double>(coord) * static_cast<long double>(grid.nm_per_unit_num) /
                         static_cast<long double>(grid.nm_per_unit_den);
  std::string text = std::to_string(static_cast<double>(nm / 1000.0L));
  while (text.size() > 1 && text.back() == '0') {
    text.pop_back();
  }
  if (!text.empty() && text.back() == '.') {
    text.pop_back();
  }
  return text;
}

bool on_grid(db::Coord coord, const PlacementGrid& grid) {
  const std::int64_t scaled = std::int64_t{coord} * grid.nm_per_unit_num;
  const std::int64_t step = grid.nm_per_unit_den * std::max<std::int64_t>(1, grid.manufacturing_nm);
  return scaled % step == 0;
}

void check_grid(const std::string& what, const db::Rect& r, const PlacementGrid& grid,
                std::vector<diag::Diagnostic>& out) {
  for (const db::Coord c : {r.x0, r.y0, r.x1, r.y1}) {
    if (!on_grid(c, grid)) {
      out.push_back(finding(codes::kPreExportError, what + " has the coordinate " + microns(c, grid) +
                                                        " um, which is not on the manufacturing grid; nothing "
                                                        "was written."));
      return;
    }
  }
}

bool touches(const db::Rect& a, const db::Rect& b) noexcept {
  return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1;
}

bool touches_boundary(const db::Rect& r, const db::Rect& box) noexcept {
  return r.x0 <= box.x0 || r.y0 <= box.y0 || r.x1 >= box.x1 || r.y1 >= box.y1;
}

void duplicate_names(const std::vector<Port>& ports, std::vector<diag::Diagnostic>& out) {
  std::map<std::string, const Port*> first;
  for (const Port& p : ports) {
    const auto [it, inserted] = first.try_emplace(p.name, &p);
    if (!inserted && it->second->index != p.index && !touches(it->second->rect, p.rect)) {
      out.push_back(finding(codes::kPreExportError, "Ports " + std::to_string(it->second->index) + " and " +
                                                        std::to_string(p.index) + " are both named " + p.name +
                                                        " and are not connected."));
    }
  }
}

void port_checks(editor::EditorState& editor, const db::CellDef& cell, const std::vector<Port>& ports,
                 std::vector<diag::Diagnostic>& out) {
  const PlacementGrid grid = placement_grid(editor);
  check_grid("The cell bounding box of " + cell.name(), cell.bbox(), grid, out);
  for (const Port& p : ports) {
    if (p.rect.x0 == p.rect.x1 || p.rect.y0 == p.rect.y1) {
      out.push_back(finding(codes::kPreExportError,
                            "Port " + p.name + " has a zero-area label; a LEF pin needs geometry."));
    }
    check_grid("Port " + p.name, p.rect, grid, out);
    const lef::LayerRecord* layer = editor.lefdef.layers.magic_to_lef(p.type);
    if (layer == nullptr || layer->layer_class != lef::LayerClass::route) {
      out.push_back(finding(codes::kPreExportWarning,
                            "Port " + p.name + " is on a layer with no LEF routing layer name in the technology."));
    }
    if (!touches_boundary(p.rect, cell.bbox())) {
      out.push_back(finding(codes::kPreExportWarning, "Port " + p.name +
                                                          " does not touch the cell bounding box; a router must "
                                                          "reach it from inside the macro area."));
    }
  }
}

void supply_checks(editor::EditorState& editor, const db::CellDef& cell, const ExportOptions& options,
                   const std::vector<Port>& ports, std::vector<diag::Diagnostic>& out) {
  for (const std::string& net : options.supply_nets) {
    const bool is_port = std::any_of(ports.begin(), ports.end(), [&](const Port& p) { return p.name == net; });
    if (!is_port) {
      out.push_back(finding(codes::kPreExportError, "Supply net " + net + " is not a port of " + cell.name() + "."));
    }
  }
  auto report = supply_check(editor, cell);
  if (report.ok() && !report.value().findings.empty()) {
    out.push_back(finding(codes::kPreExportWarning, "A block inside " + cell.name() + " has supply problems: " +
                                                        report.value().findings.front().text));
  }
}

// Blocks used anywhere under `cell` without a GDS view (Q-DIGITAL-5).
void blocks_without_gds(editor::EditorState& editor, const db::CellDef& cell, std::set<const db::CellDef*>& seen,
                        std::vector<std::string>& out) {
  if (!seen.insert(&cell).second) {
    return;
  }
  BlockStore* store = find_block_store(editor);
  for (const auto& use : cell.uses()) {
    if (use->def == nullptr) {
      continue;
    }
    if (const auto block = block_name_of(*use->def)) {
      const BlockRecord* record = store != nullptr ? store->find(*block) : nullptr;
      if (record == nullptr || !record->manifest || record->manifest->view("gds") == nullptr) {
        out.push_back(*block);
      }
      continue;
    }
    blocks_without_gds(editor, *use->def, seen, out);
  }
}

void remove_written(platform::FileSystem& files, const std::vector<platform::Path>& written) {
  for (auto it = written.rbegin(); it != written.rend(); ++it) {
    (void)files.remove(*it);
  }
}

diag::Status first_error(const cmd::CommandResult& result, std::string_view what) {
  if (result.ok()) {
    return diag::Done{};
  }
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.severity == diag::Severity::error) {
      return diag::make(codes::kPreExportError, std::string{what} + " failed: " + d.code + " " + d.text);
    }
  }
  return diag::make(codes::kPreExportError, std::string{what} + " failed.");
}

}  // namespace

std::vector<Port> cell_ports(const db::CellDef& cell) {
  std::map<std::uint32_t, Port> by_index;
  for (const db::Label& label : cell.labels()) {
    if (!label.is_port()) {
      continue;
    }
    const auto [it, inserted] = by_index.try_emplace(label.port_index);
    Port& p = it->second;
    if (inserted) {
      p = Port{label.text, label.port_index, label.port_class, label.port_use, label.rect, label.type};
    } else if (p.name != label.text) {
      // A second name on one index: listed as its own port so the duplicate check sees it.
      by_index.try_emplace(label.port_index + 0x80000000U,
                           Port{label.text, label.port_index, label.port_class, label.port_use, label.rect, label.type});
    }
  }
  std::vector<Port> out;
  for (auto& [index, port] : by_index) {
    out.push_back(std::move(port));
  }
  return out;
}

diag::Outcome<std::string> verilog_blackbox(const std::vector<Port>& ports, std::string_view cell,
                                            std::string_view hefesto_version) {
  if (ports.size() > kMaxVerilogPorts) {
    return diag::make(codes::kPreExportError, "Cell " + std::string{cell} + " has " + std::to_string(ports.size()) +
                                                  " ports; the .vh limit is " + std::to_string(kMaxVerilogPorts) +
                                                  " (Q-DIGITAL-18).");
  }
  const std::vector<std::string> signals = signal_entries(ports);
  if (signals.empty()) {
    return diag::make(codes::kNoPorts, "Cell " + std::string{cell} + " has no non-supply ports; it is not exported.");
  }
  std::string out = "// Black-box module generated by Hefesto " + std::string{hefesto_version} + " from cell " +
                    std::string{cell} + "\n(* blackbox *)\nmodule " + std::string{cell} + " (\n`ifdef USE_POWER_PINS\n";
  for (const Port& p : ports) {
    if (is_supply(p.use)) {
      out += "    inout " + p.name + ",\n";
    }
  }
  out += "`endif\n";
  for (std::size_t i = 0; i < signals.size(); ++i) {
    out += "    " + signals[i] + (i + 1 < signals.size() ? ",\n" : "\n");
  }
  return out + ");\nendmodule\n";
}

diag::Outcome<std::string> verilog_blackbox(const db::CellDef& cell, std::string_view hefesto_version) {
  return verilog_blackbox(cell_ports(cell), cell.name(), hefesto_version);
}

std::vector<diag::Diagnostic> pre_export_checks(editor::EditorState& editor, const db::CellDef& cell,
                                                const ExportOptions& options) {
  std::vector<diag::Diagnostic> out;
  const std::vector<Port> ports = cell_ports(cell);
  duplicate_names(ports, out);
  port_checks(editor, cell, ports, out);
  supply_checks(editor, cell, options, ports, out);
  return out;
}

std::string macro_json(std::string_view cell, bool with_spice) {
  const std::string c{cell};
  std::string out = "{\n    \"" + c + "\": {\n        \"gds\": [\n            \"dir::gds/" + c +
                    ".gds\"\n        ],\n        \"lef\": [\n            \"dir::lef/" + c +
                    ".lef\"\n        ],\n        \"vh\": [\n            \"dir::vh/" + c + ".vh\"\n        ]";
  if (with_spice) {
    out += ",\n        \"spice\": [\n            \"dir::spice/" + c + ".spice\"\n        ]";
  }
  return out + "\n    }\n}\n";
}

std::vector<std::string> MacroPackage::paths() const {
  std::vector<std::string> out = {"gds/" + cell + ".gds", "lef/" + cell + ".lef", "vh/" + cell + ".vh"};
  if (options.spice) {
    out.push_back("spice/" + cell + ".spice");
  }
  out.emplace_back("macro.json");
  return out;
}

diag::Outcome<MacroPackage> plan_macro_export(editor::EditorState& editor, const db::CellDef& cell,
                                              const ExportOptions& options) {
  if (options.platform != HostPlatform::desktop) {
    return diag::make(codes::kDesktopOnly, "Exporting macro packages is available only in the desktop app.");
  }
  std::vector<std::string> missing;
  std::set<const db::CellDef*> seen;
  blocks_without_gds(editor, cell, seen, missing);
  if (!missing.empty()) {
    return diag::make(codes::kExportNoGds, "Cell " + cell.name() + " contains block " + missing.front() +
                                               " without a GDS view; macro export is refused (Q-DIGITAL-5).");
  }
  MacroPackage package;
  package.cell = cell.name();
  package.options = options;
  for (diag::Diagnostic& d : pre_export_checks(editor, cell, options)) {
    if (d.severity == diag::Severity::error) {
      return d;
    }
    package.warnings.push_back(std::move(d));
  }
  const std::string version = options.hefesto_version.empty() ? std::string{hefesto::version()} : options.hefesto_version;
  auto vh = verilog_blackbox(cell, version);
  if (!vh.ok()) {
    return vh.error();
  }
  package.vh = std::move(vh).value();
  package.json = macro_json(package.cell, options.spice.has_value());
  return package;
}

namespace {

// A file system that renames files only (the in-memory one): claim the final
// folder, move each file into it, then drop the temporary folders. Never
// merges into a folder that exists (Q-DIGITAL-83).
template <typename Fail>
diag::Status move_files(platform::FileSystem& files, const std::vector<platform::Path>& written,
                        const platform::Path& temp, const platform::Path& final_dir, const Fail& fail) {
  const auto claimed = files.create_directory_new(final_dir);
  if (!claimed.ok()) {
    return fail(claimed.error());
  }
  if (!claimed.value()) {
    return fail(diag::make(codes::kOutputExists, final_dir.generic_string() + " already exists; nothing was written."));
  }
  std::vector<platform::Path> moved{final_dir};
  for (const platform::Path& path : written) {
    if (files.list(path).ok()) {
      continue;  // a folder
    }
    const platform::Path to = final_dir / path.lexically_relative(temp);
    if (auto made = files.create_directories(to.parent_path()); !made.ok()) {
      return fail(made.error());
    }
    if (auto ok = files.rename(path, to); !ok.ok()) {
      remove_written(files, moved);
      return fail(ok.error());
    }
    moved.push_back(to);
  }
  remove_written(files, written);
  return diag::Done{};
}

}  // namespace

namespace {

diag::Diagnostic exists_error(const platform::Path& dir) {
  return diag::make(codes::kOutputExists, dir.generic_string() + " already exists; nothing was written.");
}

// The package's folders under `temp`, each added to `written` before temp's
// own entry is removed (files are pushed after them, so removed first).
diag::Status make_folders(platform::FileSystem& files, const MacroPackage& package, const platform::Path& temp,
                          std::vector<platform::Path>& written) {
  for (const char* sub : {"gds", "lef", "vh", "spice"}) {
    if (std::string_view{sub} == "spice" && !package.options.spice) {
      continue;
    }
    if (auto made = files.create_directories(temp / sub); !made.ok()) {
      return made.error();
    }
    written.insert(written.begin() + 1, temp / sub);
  }
  return diag::Done{};
}

// The GDS, LEF and text files of the package under `temp`.
diag::Status write_files(editor::EditorState& editor, platform::FileSystem& files, db::CellDef& cell,
                         const MacroPackage& package, const platform::Path& temp, std::vector<platform::Path>& written) {
  gds::GdsWriteOptions gds_options;
  gds_options.settings = editor.mask.gds;
  gds_options.files = &files;
  gds_options.time_zone = editor.mask.time_zone;
  const platform::Path gds_path = temp / "gds" / (package.cell + ".gds");
  written.push_back(gds_path);
  if (auto ok = first_error(gds::write(editor, cell, gds_path, gds_options), "gds write"); !ok.ok()) {
    return ok;
  }
  lef::LefWriteOptions lef_options;
  lef_options.files = &files;
  if (!package.options.full_lef) {
    lef_options.hide = 0;
  }
  if (package.options.pin_only) {
    lef_options.pin_only = 0;
  }
  const platform::Path lef_path = temp / "lef" / (package.cell + ".lef");
  written.push_back(lef_path);
  if (auto ok = first_error(lef::write(editor, cell, lef_path, lef_options), "lef write"); !ok.ok()) {
    return ok;
  }
  std::vector<std::pair<platform::Path, const std::string*>> texts = {
      {temp / "vh" / (package.cell + ".vh"), &package.vh}, {temp / "macro.json", &package.json}};
  if (package.options.spice) {
    texts.emplace_back(temp / "spice" / (package.cell + ".spice"), &*package.options.spice);
  }
  for (const auto& [path, text] : texts) {
    written.push_back(path);
    if (auto ok = files.write_atomic(path, *text); !ok.ok()) {
      return ok;
    }
  }
  return diag::Done{};
}

}  // namespace

diag::Status write_macro_package(editor::EditorState& editor, platform::FileSystem& files, const MacroPackage& package,
                                 const platform::Path& parent) {
  const platform::Path final_dir = parent / package.cell;
  if (files.exists(final_dir)) {
    return exists_error(final_dir);
  }
  db::CellDef* cell = editor.cells.find(package.cell);
  if (cell == nullptr) {
    return diag::make(codes::kPreExportError, "Cell " + package.cell + " is not loaded.");
  }
  const platform::Path temp = parent / ("." + package.cell + ".export-tmp");
  // The temporary folder must be new: a leftover of an earlier export would
  // otherwise be shipped with this one (Q-DIGITAL-83).
  if (files.exists(temp)) {
    return diag::make(codes::kOutputExists, temp.generic_string() +
                                                " is left from an earlier export; remove it and export again. "
                                                "Nothing was written.");
  }
  std::vector<platform::Path> written{temp};
  const auto fail = [&](diag::Diagnostic d) -> diag::Status {
    remove_written(files, written);
    return d;
  };
  if (auto ok = make_folders(files, package, temp, written); !ok.ok()) {
    return fail(ok.error());
  }
  if (auto ok = write_files(editor, files, *cell, package, temp, written); !ok.ok()) {
    return fail(ok.error());
  }
  if (files.exists(final_dir)) {  // made while this export was writing
    return fail(exists_error(final_dir));
  }
  if (files.rename(temp, final_dir).ok()) {
    return diag::Done{};
  }
  return move_files(files, written, temp, final_dir, fail);
}

}  // namespace hefesto::digital::macro

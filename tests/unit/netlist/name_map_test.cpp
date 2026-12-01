// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// netlist::NameMap and netlist::spice::render_with_map (M9 R5, MAPS;
// openspec/changes/m9-lvs-simulation design.md D4, D16, D24; Q-LVS-33 (a);
// tasks.md 11.1):
// - the map's ordering and lookups;
// - render_with_map's text equals render()'s on every NETLIST golden case
//   that runs without a PDK (its commands replayed in process; no capture);
// - every net and device of the NETLIST-PDK inputs has a map entry,
//   and each net's layout point lies on its node: the extractor's node
//   (its connected region on the entry's layer) at the point carries the
//   entry's layout name (skipped when the PDK set is not in .cache/pdks).
//
// Owner: MAPS.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/netlist/name_map.hpp"
#include "hefesto/netlist/spice/spice.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/extract/node/labels.hpp"
#include "hefesto/extract/node/names.hpp"
#include "hefesto/extract/node/regions.hpp"
#include "hefesto/extract/tech/style.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/line.hpp"
#include "reference_data.hpp"

namespace {

namespace fs = std::filesystem;
namespace netlist = hefesto::netlist;
namespace spice = hefesto::netlist::spice;

const fs::path kSource{HEFESTO_SOURCE_DIR};

netlist::NetEntry net(std::string name, std::string layout, std::string scope = {}) {
  return netlist::NetEntry{std::move(name), std::move(layout), std::move(scope), {}};
}

// A command session on the local disk, in a fresh directory that becomes the
// current directory (ctest runs each case in its own process).
struct DiskSession {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, false, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher;
  hefesto::diag::CollectingSink printed;

  DiskSession() {
    REQUIRE(hefesto::cmd::register_all_commands(registry));
    dispatcher = std::make_unique<hefesto::cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->add_sink(printed);
  }

  hefesto::cmd::CommandResult run(std::string_view line) {
    hefesto::cmd::CommandResult last = hefesto::cmd::CommandResult::success();
    for (auto& r : hefesto::ui::run_command_line(*dispatcher, line, hefesto::cmd::Origin::script)) {
      last = std::move(r);
    }
    (void)printed.take();
    return last;
  }
};

fs::path fresh_directory(std::string_view tag) {
  static const std::string process = std::to_string(std::random_device{}());
  static int counter = 0;
  const fs::path dir = fs::temp_directory_path() / ("hefesto_maps_" + std::string{tag} + "_" + process + "_" +
                                                    std::to_string(counter++));
  fs::remove_all(dir);
  fs::create_directories(dir);
  return dir;
}

// The commands of a NETLIST case's commands.tcl that run without Tcl: the
// `probe {...}` bodies and the plain lines of the script block.
std::vector<std::string> case_commands(const fs::path& script) {
  std::ifstream in(script);
  std::vector<std::string> out;
  std::string line;
  bool in_block = false;
  while (std::getline(in, line)) {
    if (line.starts_with("addpath ")) {
      out.push_back(line);
      continue;
    }
    if (line.starts_with("if {[catch {")) {
      in_block = true;
      continue;
    }
    if (!in_block || line.starts_with("}") || line.find_first_of("$[") != std::string::npos) {
      continue;
    }
    if (line.starts_with("probe {") && line.ends_with("}")) {
      out.push_back(line.substr(7, line.size() - 8));
    } else if (!line.starts_with("probe") && !line.starts_with("puts") && !line.starts_with("file ") &&
               !line.starts_with("foreach") && !line.starts_with("set ") && !line.starts_with("quit") &&
               !line.starts_with(" ")) {
      out.push_back(line);
    }
  }
  return out;
}

// render() and render_with_map() of `cell` with `settings` give the same
// outcome and text.
void same_text(hefesto::editor::EditorState& editor, const std::string& cell, const spice::SpiceSettings& settings,
               int& compared) {
  const auto plain = spice::render(editor, cell, settings);
  const auto mapped = spice::render_with_map(editor, cell, settings);
  REQUIRE(plain.ok() == mapped.ok());
  if (plain.ok()) {
    CHECK(plain.value() == mapped.value().text);
    ++compared;
  } else {
    CHECK(plain.error().text == mapped.error().text);
  }
}

// The root cells of a case: its input/*.ext files.
std::vector<std::string> ext_cells(const fs::path& input) {
  std::vector<std::string> cells;
  for (const auto& entry : fs::directory_iterator(input)) {
    if (entry.path().extension() == ".ext") {
      cells.push_back(entry.path().stem().string());
    }
  }
  std::sort(cells.begin(), cells.end());
  return cells;
}

void compare_case(const fs::path& case_dir, int& compared) {
  const fs::path work = fresh_directory(case_dir.filename().string());
  fs::copy(case_dir / "input", work / "input", fs::copy_options::recursive);
  const fs::path previous = fs::current_path();
  fs::current_path(work);
  {
    DiskSession s;
    const std::vector<std::string> cells = ext_cells(work / "input");
    for (const std::string& line : case_commands(case_dir / "input/commands.tcl")) {
      (void)s.run(line);
      if (line.starts_with("ext2spice")) {
        for (const std::string& cell : cells) {
          same_text(s.editor, cell, s.editor.netlist.spice, compared);
        }
      }
    }
    for (const std::string& cell : cells) {
      spice::SpiceSettings flat = s.editor.netlist.spice;
      flat.hierarchy = false;
      same_text(s.editor, cell, flat, compared);
      same_text(s.editor, cell, spice::SpiceSettings::lvs(s.editor.netlist.spice), compared);
    }
  }
  fs::current_path(previous);
  fs::remove_all(work);
}

}  // namespace

TEST_CASE("NameMap sorts its entries and finds nets, layout names and devices",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  auto map = netlist::NameMap::make({net("b", "B"), net("a", "Z"), net("a", "Y", "inv"), net("c", "B")},
                                    {netlist::DeviceEntry{"M2", {}, {}, {}}, netlist::DeviceEntry{"M1", {"x0"}, {}, {}}});
  REQUIRE(map.nets.size() == 4);
  CHECK(map.nets[0].netlist_name == "a");
  CHECK(map.nets[0].hier_path.empty());
  CHECK(map.nets[3].hier_path == "inv");
  CHECK(map.devices.front().netlist_name == "M1");
  REQUIRE(map.find_net("a") != nullptr);
  CHECK(map.find_net("a")->layout_name == "Z");
  CHECK(map.find_net("a", "inv")->layout_name == "Y");
  CHECK(map.find_net("q") == nullptr);
  CHECK(map.find_layout_name("B")->netlist_name == "b");
  CHECK(map.find_layout_names("B").size() == 2);
  CHECK(map.find_layout_name("nothing") == nullptr);
  CHECK(map.find_device("M1")->use_path == std::vector<std::string>{"x0"});
  CHECK(map.find_device("M1", "inv") == nullptr);
  CHECK(netlist::NameMap::make(map.nets, map.devices) == map);  // deterministic
}

TEST_CASE("render_with_map writes render's text on every NETLIST golden case",
          "[cap:netlist-spice-options][req:Run arguments and output file]") {
  int compared = 0;
  int cases = 0;
  for (const auto& entry : fs::directory_iterator(kSource / "tests/golden/NETLIST/cases")) {
    const std::string id = entry.path().filename().string();
    if (id.starts_with("NETLIST-PDK") || !fs::exists(entry.path() / "input/commands.tcl")) {
      continue;  // the PDK cases need the staged PDK: see the next test
    }
    INFO(id);
    compare_case(entry.path(), compared);
    ++cases;
  }
  CHECK(cases > 60);
  CHECK(compared > 100);
}

namespace {

// Every element line of `text` (its first word), by section: the section is
// empty at the top level and the subcircuit's name inside `.subckt`, as
// render_with_map scopes the map of hierarchical output.
std::vector<std::pair<std::string, std::string>> element_names(const std::string& text, const std::string& root) {
  std::vector<std::pair<std::string, std::string>> out;
  std::istringstream in(text);
  std::string line;
  std::string scope;
  while (std::getline(in, line)) {
    if (line.starts_with(".subckt ")) {
      const std::string name = line.substr(8, line.find(' ', 8) - 8);
      scope = name == root ? std::string{} : name;
    } else if (line.starts_with(".ends")) {
      scope.clear();
    } else if (!line.empty() && std::string_view{"MXRCDQV"}.find(line.front()) != std::string_view::npos) {
      out.emplace_back(scope, line.substr(0, line.find(' ')));
    }
  }
  return out;
}

// A duplicate label renamed by the capture's unique pass (`VGND_uq0`) names
// the node of the label `VGND` in the layout.
std::string without_unique_suffix(const std::string& name) {
  const auto at = name.rfind("_uq");
  if (at == std::string::npos || at + 3 == name.size() ||
      name.find_first_not_of("0123456789", at + 3) != std::string::npos) {
    return name;
  }
  return name.substr(0, at);
}

// The extractor's nodes of a cell (find_nodes and attach_labels, as the
// `.ext` writer names them): for a point on a type, every name of the node
// there (the generated or selected name and its name labels).
struct NodeNames {
  const hefesto::db::CellDef* def = nullptr;
  hefesto::extract::RegionFinder finder;
  hefesto::extract::NodeRegionList nodes;
  std::vector<std::set<std::string>> names;

  [[nodiscard]] const std::set<std::string>* at(const hefesto::tech::Technology& technology, const std::string& type,
                                                hefesto::db::Point p) const {
    const auto id = technology.find_type(type);
    if (!id.ok()) {
      return nullptr;
    }
    const auto plane = technology.home_plane(*id.id);
    if (!plane) {
      return nullptr;
    }
    const hefesto::db::Plane& paint = def->plane(*plane);
    const auto index = finder.node_of(paint, paint.tile_at(p), nodes.size());
    return index ? &names[*index] : nullptr;
  }
};

NodeNames layout_nodes(const hefesto::db::CellDef& def, const hefesto::tech::Technology& technology,
                       const hefesto::extract::ExtStyle& style) {
  NodeNames out{&def, hefesto::extract::RegionFinder{technology}, {}, {}};
  out.finder.keep_clients = true;
  hefesto::compat::CompatSettings compat;
  auto nodes = out.finder.find_nodes(def, style, hefesto::extract::NodePassOptions{});
  REQUIRE(nodes.ok());
  out.nodes = std::move(nodes).value();
  hefesto::extract::attach_labels(def, out.finder, out.nodes, style, technology, hefesto::extract::LabelPassOptions{},
                                  compat);
  for (const auto& node : out.nodes) {
    std::set<std::string> all{hefesto::extract::node_name(node, technology, compat)};
    for (const auto& label : node.labels) {
      all.insert(label.text);
    }
    out.names.push_back(std::move(all));
  }
  return out;
}

// One NETLIST-PDK input set: the captured `.ext` files of `extract_case`,
// netlisted flat without parasitics in a session with the PDK's tech and the
// magicrc's `scalegrid`; the connectivity check runs when the .mag library
// is in the set. `substrate` is the node name of the implicit substrate
// (no paint in a cell). Returns the nets and devices checked.
struct PdkCase {
  std::optional<fs::path> tech;
  std::optional<fs::path> library;
  std::string extract_case;
  std::string scalegrid;
  std::string substrate;
};

std::pair<int, int> check_pdk_case(const PdkCase& pdk) {
  const fs::path ext = kSource / "tests/golden/EXTRACT/cases" / pdk.extract_case / "expected/collected/ext";
  if (!pdk.tech || !fs::is_directory(ext)) {
    return {0, 0};
  }
  const fs::path work = fresh_directory("pdk");
  fs::current_path(work);
  DiskSession s;
  REQUIRE(s.run("tech load " + pdk.tech->string() + " -noprompt").ok());
  REQUIRE(s.run("scalegrid " + pdk.scalegrid).ok());  // as the PDK's magicrc does before the capture
  if (pdk.library) {
    REQUIRE(s.run("addpath " + pdk.library->string()).ok());
  }
  // No parasitic capacitor or resistor lines: every element line is a
  // device (parasitics have no device entry).
  spice::SpiceSettings flat;
  flat.cthresh = std::numeric_limits<double>::infinity();
  flat.search_path = {ext.string()};
  int nets = 0;
  int devices = 0;
  for (const std::string& cell : ext_cells(ext)) {
    INFO(pdk.extract_case << " " << cell);
    const auto rendered = spice::render_with_map(s.editor, cell, flat);
    REQUIRE(rendered.ok());
    const netlist::NameMap& map = rendered.value().names;
    for (const auto& [scope, name] : element_names(rendered.value().text, cell)) {
      INFO("device " << name);
      CHECK(map.find_device(name, scope) != nullptr);
      ++devices;
    }
    for (const netlist::NetEntry& entry : map.nets) {
      CHECK(entry.layout() != nullptr);
    }
    // The connectivity check needs the cell's layout: pdk_lib, the capture's
    // wrapper of the whole library, has no .mag in the PDK.
    if (!pdk.library || map.nets.empty() || !fs::exists(*pdk.library / (cell + ".mag")) ||
        !s.run("load " + cell).ok()) {
      continue;
    }
    const hefesto::db::CellDef* def = s.editor.cells.find(cell);
    REQUIRE(def != nullptr);
    if (!def->uses().empty()) {
      continue;  // the check reads one cell's regions; a cell with subcells is covered by its leaves
    }
    const NodeNames names = layout_nodes(*def, *s.editor.technology, *s.editor.extract.current);
    for (const netlist::NetEntry& entry : map.nets) {
      const netlist::LayoutPoint* point = entry.layout();
      REQUIRE(point != nullptr);
      CHECK(point->use_path.empty());  // a flat standard cell
      INFO(entry.netlist_name << " at " << point->point.x << "," << point->point.y << " on " << point->type);
      const auto found = names.at(*s.editor.technology, point->type, point->point);
      if (found == nullptr) {
        // The implicit substrate's node has no paint in the cell, so no
        // region holds its point.
        CHECK(entry.layout_name == pdk.substrate);
        continue;
      }
      CHECK(found->contains(without_unique_suffix(entry.layout_name)));
      ++nets;
    }
  }
  return {nets, devices};
}

}  // namespace

TEST_CASE("every net and device of the NETLIST-PDK inputs maps to a point on its node",
          "[cap:lvs-command][req:Layout netlist from extraction]") {
  namespace t = hefesto::test;
  const auto sky130 = check_pdk_case(
      {t::pinned_sky130a_tech(), t::pinned_library(t::kSky130A), "EXTRACT-PDK-sky130_fd_sc_hd", "1 2", "VNB"});
  const auto gf180 = check_pdk_case({t::pinned_gf180mcud_tech(), t::pinned_library(t::kGf180mcuD),
                                     "EXTRACT-PDK-gf180mcu_fd_sc_mcu7t5v0", "1 10", "VPW"});
  // The ihp set has no .mag library: map entries only, no connectivity.
  const auto ihp = check_pdk_case({t::pinned_ihp_sg13g2_tech(), std::nullopt, "EXTRACT-PDK-sg13g2_stdcell", "1 2", ""});
  if (sky130.second + gf180.second + ihp.second == 0) {
    SKIP("no PDK set is in .cache/pdks");
  }
  if (sky130.second > 0) {
    CHECK(sky130.first > 1000);
    CHECK(sky130.second > 1000);
  }
  if (gf180.second > 0) {
    CHECK(gf180.first > 500);
  }
}

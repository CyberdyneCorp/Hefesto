// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Node and coupling capacitance overlays (capacitance.hpp; openspec/changes/
// m10-3d-view/design.md D16, task 15.2).
//
// Owner: OVERLAY (round 7).

#include <cmath>
#include <string>
#include <unordered_map>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/extflat/hierarchy.hpp"
#include "hefesto/view3d/overlay/capacitance.hpp"
#include "view3d/overlay/internal.hpp"

namespace hefesto::view3d::overlay {

namespace {

constexpr double kAttofaradsPerFemtofarad = 1000.0;

diag::Diagnostic no_ext_data(std::string_view cell, const std::string& reason) {
  return diag::make_native(detail::kNoExtData, "No extraction data for the overlay: " + std::string{cell} +
                                                   ".ext could not be read (" + reason +
                                                   "); run `extract` on the cell first.");
}

CapacitanceData collect(std::string_view cell, const extflat::Netlist& netlist, std::size_t cap) {
  CapacitanceData data;
  data.cell = std::string{cell};
  for (const extflat::FlatNode& node : netlist.nodes()) {
    if (data.nodes.size() >= cap) {
      data.truncated = true;
      break;
    }
    data.nodes.push_back(CapNode{node.name, node.layer, node.location,
                                 static_cast<double>(node.raw_cap) / kAttofaradsPerFemtofarad, node.substrate});
  }
  for (const extflat::FlatCap& c : netlist.caps) {
    if (data.couplings.size() >= cap) {
      data.truncated = true;
      break;
    }
    data.couplings.push_back(Coupling{c.a, c.b, c.cap / kAttofaradsPerFemtofarad});
  }
  return data;
}

std::unordered_map<std::string, std::size_t> node_index(const CapacitanceData& data) {
  std::unordered_map<std::string, std::size_t> index;
  index.reserve(data.nodes.size());
  for (std::size_t i = 0; i < data.nodes.size(); ++i) {
    index.emplace(data.nodes[i].name, i);
  }
  return index;
}

/// The tile type of a node's layer, nullopt without a technology.
std::optional<tech::TileType> node_type(const editor::EditorState& editor, const CapNode& node) {
  return editor.technology ? layer_type(*editor.technology, node.layer) : std::nullopt;
}

/// The legend range of the couplings: that of |C| (a coupling capacitance
/// may be negative; the markers are colored by |C|).
void fit_magnitude_range(Dataset& ds) {
  Dataset magnitudes;
  magnitudes.values.reserve(ds.values.size());
  for (const Value& v : ds.values) {
    magnitudes.values.push_back(Value{std::string{}, std::abs(v.value)});
  }
  fit_range(magnitudes);
  ds.min = magnitudes.min;
  ds.max = magnitudes.max;
}

}  // namespace

diag::Outcome<CapacitanceData> read_capacitance(cell::LookupContext& ctx, std::string_view cell,
                                                const CapacitanceOptions& options) {
  extflat::ReadOptions read;
  read.magic_compat = options.magic_compat;
  read.limits = options.limits;
  auto hierarchy = extflat::read(ctx, cell, read);
  if (!hierarchy.ok()) {
    return no_ext_data(cell, hierarchy.error().text);
  }
  auto netlist = extflat::flatten(hierarchy.value(), extflat::FlatFlags::flat_nodes | extflat::FlatFlags::flat_caps,
                                  extflat::FlattenOptions{}, ctx.sink);
  if (!netlist.ok()) {
    return no_ext_data(cell, netlist.error().text);
  }
  CapacitanceData data = collect(cell, netlist.value(), options.max_values);
  if (data.truncated) {
    ctx.sink.emit(diag::make_native(detail::kCapReached, std::string{cell} + ".ext: only the first " +
                                                               std::to_string(options.max_values) +
                                                               " nodes and couplings are shown."));
  }
  return data;
}

OverlayScene missing_data_scene(OverlayKind kind, const std::string& reason) {
  OverlayScene scene;
  scene.kind = kind;
  scene.dataset.name = std::string{overlay_label(kind)};
  scene.dataset.unit = std::string{detail::kind_unit(kind)};
  scene.legend = make_legend(scene.dataset, heat_map(), kMinLegendTicks);
  scene.legend.notice = reason;
  scene.legend.ticks.clear();
  scene.notice = reason;
  return scene;
}

std::vector<double> total_capacitance(const CapacitanceData& data) {
  std::vector<double> totals;
  totals.reserve(data.nodes.size());
  for (const CapNode& node : data.nodes) {
    totals.push_back(node.cap_fF);
  }
  const auto index = node_index(data);
  for (const Coupling& c : data.couplings) {
    for (const std::string* name : {&c.a, &c.b}) {
      if (const auto it = index.find(*name); it != index.end()) {
        totals[it->second] += c.cap_fF;
      }
    }
  }
  return totals;
}

OverlayScene capacitance_scene(const MeshModel& mesh, const editor::EditorState& editor, const WindowState& window,
                               const CapacitanceData& data, const GeometryOptions& options) {
  OverlayScene scene;
  scene.kind = OverlayKind::node_capacitance;
  Dataset& ds = scene.dataset;
  ds.name = "Total node capacitance";
  ds.unit = "fF";
  ds.key_kind = KeyKind::net;
  ds.truncated = data.truncated;
  const std::vector<double> totals = total_capacitance(data);
  std::vector<std::size_t> nodes;  // the node of each value
  for (std::size_t i = 0; i < data.nodes.size(); ++i) {
    if (!data.nodes[i].substrate && add_value(ds, data.nodes[i].name, totals[i])) {
      nodes.push_back(i);
    }
  }
  fit_range(ds);
  const ColorMap map = heat_map();
  NetGeometry geometry(mesh, editor, window, options);
  std::size_t unplaced = 0;
  for (std::size_t v = 0; v < nodes.size() && !geometry.truncated(); ++v) {
    const CapNode& node = data.nodes[nodes[v]];
    const std::optional<tech::TileType> type = node_type(editor, node);
    if (!type) {
      ++unplaced;
      continue;
    }
    (void)geometry.add_net(NetSeed{node.location, *type}, color_of(map, ds.values[v].value, ds.min, ds.max), v);
  }
  geometry.take_into(scene);
  scene.legend = make_legend(ds, map, detail::kDefaultTicks);
  detail::finish_notices(scene, geometry.has_cell(), unplaced, "nets have no layer to draw them on");
  return scene;
}

OverlayScene coupling_scene(const MeshModel& mesh, const editor::EditorState& editor, const WindowState& window,
                            const CapacitanceData& data, double threshold_fF, const GeometryOptions& options) {
  OverlayScene scene;
  scene.kind = OverlayKind::coupling_capacitance;
  Dataset& ds = scene.dataset;
  ds.name = "Coupling capacitance";
  ds.unit = "fF";
  ds.key_kind = KeyKind::element;
  ds.threshold = threshold_fF;
  ds.truncated = data.truncated;
  std::vector<const Coupling*> kept;
  std::size_t hidden = 0;
  for (const Coupling& c : data.couplings) {
    if (!passes_threshold(ds, c.cap_fF)) {
      ++hidden;
    } else if (add_value(ds, c.a + " " + c.b, c.cap_fF)) {
      kept.push_back(&c);
    }
  }
  fit_magnitude_range(ds);
  const ColorMap map = heat_map();
  const NetGeometry geometry(mesh, editor, window, options);
  const auto index = node_index(data);
  std::size_t unplaced = 0;
  for (std::size_t v = 0; v < kept.size(); ++v) {
    const auto a = index.find(kept[v]->a);
    const auto b = index.find(kept[v]->b);
    if (a == index.end() || b == index.end()) {
      ++unplaced;
      continue;
    }
    if (scene.edges.size() >= options.limits.max_edges) {
      scene.truncated = true;
      break;
    }
    const CapNode& na = data.nodes[a->second];
    const CapNode& nb = data.nodes[b->second];
    detail::push_edge(scene, geometry.point(na.location, node_type(editor, na)),
                      geometry.point(nb.location, node_type(editor, nb)),
                      color_of(map, std::abs(ds.values[v].value), ds.min, ds.max), ds.values[v].value, ds.unit, v);
  }
  scene.legend = make_legend(ds, map, detail::kDefaultTicks);
  if (hidden > 0) {
    add_notice(scene, std::to_string(hidden) + " coupling capacitors below " +
                          format_with_unit(threshold_fF, "fF") + " are hidden.");
  }
  detail::finish_notices(scene, geometry.has_cell(), unplaced, "coupling capacitors name a node with no position");
  return scene;
}

}  // namespace hefesto::view3d::overlay

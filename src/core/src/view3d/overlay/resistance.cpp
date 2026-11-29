// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The resistance-network overlay (resistance.hpp; openspec/changes/
// m10-3d-view/design.md D16, task 15.3).
//
// Owner: OVERLAY (round 7).

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/view3d/overlay/resistance.hpp"
#include "view3d/overlay/internal.hpp"
#include "view3d/overlay/record_gate.hpp"

namespace hefesto::view3d::overlay {

namespace {

constexpr double kMilliohmsPerOhm = 1000.0;
constexpr double kAttofaradsPerFemtofarad = 1000.0;

std::optional<double> parse_real(const std::string& s) {
  if (s.empty()) {
    return std::nullopt;
  }
  char* end = nullptr;
  const double v = std::strtod(s.c_str(), &end);
  if (end != s.c_str() + s.size() || !std::isfinite(v)) {
    return std::nullopt;
  }
  return v;
}

std::optional<db::Coord> parse_coord(const std::string& s) {
  db::Coord v = 0;
  const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
  if (ec != std::errc{} || ptr != s.data() + s.size()) {
    return std::nullopt;
  }
  return v;
}

bool apply_scale(const std::vector<std::string>& t, ResistanceNetwork& net) {
  if (t.size() < 3) {
    return false;
  }
  const auto r = parse_real(t[1]);
  const auto c = parse_real(t[2]);
  if (!r || !c) {
    return false;
  }
  net.resist_scale = *r;
  net.cap_scale = *c;
  return true;
}

bool apply_rnode(const std::vector<std::string>& t, ResistanceNetwork& net) {
  if (t.size() < 7) {
    return false;
  }
  const auto c = parse_real(t[3]);
  const auto x = parse_coord(t[4]);
  const auto y = parse_coord(t[5]);
  if (!c || !x || !y) {
    return false;
  }
  net.nodes.push_back(ResNode{t[1], db::Point{*x, *y}, t[6], *c * net.cap_scale / kAttofaradsPerFemtofarad});
  return true;
}

bool apply_resist(const std::vector<std::string>& t, ResistanceNetwork& net) {
  const auto r = t.size() >= 4 ? parse_real(t[3]) : std::nullopt;
  if (!r) {
    return false;
  }
  net.edges.push_back(ResEdge{t[1], t[2], *r * net.resist_scale / kMilliohmsPerOhm});
  return true;
}

/// One record into `net`; false when it is a malformed scale, rnode or
/// resist record.
bool apply(const std::vector<std::string>& t, ResistanceNetwork& net) {
  const std::string& key = t.front();
  if (key == "scale") {
    return apply_scale(t, net);
  }
  if (key == "rnode") {
    return apply_rnode(t, net);
  }
  if (key == "resist") {
    return apply_resist(t, net);
  }
  return true;  // killnode, device records and anything else: not drawn
}

diag::Diagnostic no_res_data(std::string_view cell, const std::string& reason) {
  return diag::make_native(detail::kNoResData, "No resistance network for the overlay: " + std::string{cell} +
                                                   ".res.ext could not be read (" + reason +
                                                   "); run `extresist` on the cell first.");
}

/// Where an endpoint is drawn: its location and layer type.
struct Endpoint {
  db::Point location;
  std::optional<tech::TileType> type;
};

std::unordered_map<std::string, Endpoint> endpoints(const editor::EditorState& editor,
                                                    const ResistanceNetwork& network,
                                                    const CapacitanceData* ext_nodes) {
  const auto type_of = [&](const std::string& layer) {
    return editor.technology ? layer_type(*editor.technology, layer) : std::nullopt;
  };
  std::unordered_map<std::string, Endpoint> out;
  for (const ResNode& n : network.nodes) {
    out.insert_or_assign(n.name, Endpoint{n.location, type_of(n.layer)});
  }
  if (ext_nodes != nullptr) {
    for (const CapNode& n : ext_nodes->nodes) {
      out.try_emplace(n.name, Endpoint{n.location, type_of(n.layer)});
    }
  }
  return out;
}

}  // namespace

ResistanceNetwork parse_resistance(std::span<const extflat::OverlayRecord> records, std::size_t max_records) {
  ResistanceNetwork net;
  std::size_t count = 0;
  for (const extflat::OverlayRecord& record : records) {
    if (count++ >= max_records) {
      net.truncated = true;
      break;
    }
    if (!record.tokens.empty() && !apply(record.tokens, net)) {
      ++net.malformed;
    }
  }
  return net;
}

diag::Outcome<ResistanceNetwork> read_resistance(cell::LookupContext& ctx, std::string_view cell,
                                                 const ResistanceOptions& options) {
  extflat::ReadOptions read;
  read.magic_compat = options.magic_compat;
  read.limits = options.limits;
  // E2's record and token caps are checked on the text, before the reader
  // tokenizes it (record_gate.hpp).
  detail::RecordGate gate(ctx.fs, detail::RecordBounds{options.max_records, options.max_tokens});
  cell::LookupContext gated{gate, ctx.paths, ctx.vars, ctx.sink};
  auto records = extflat::read_res_overlay(gated, cell, read);
  if (gate.refused()) {
    return no_res_data(cell, *gate.refused());
  }
  if (!records.ok()) {
    return no_res_data(cell, records.error().text);
  }
  if (records.value().size() > options.max_records) {  // E2: the load fails, the view keeps drawing
    return no_res_data(cell, "more than " + std::to_string(options.max_records) + " records");
  }
  ResistanceNetwork net = parse_resistance(records.value(), options.max_records);
  net.cell = std::string{cell};
  if (net.malformed > 0) {
    ctx.sink.emit(diag::make_native(detail::kMalformed, std::string{cell} + ".res.ext: " +
                                                            std::to_string(net.malformed) +
                                                            " malformed records skipped."));
  }
  return net;
}

OverlayScene resistance_scene(const MeshModel& mesh, const editor::EditorState& editor, const WindowState& window,
                              const ResistanceNetwork& network, const CapacitanceData* ext_nodes,
                              const GeometryOptions& options) {
  OverlayScene scene;
  scene.kind = OverlayKind::resistance_network;
  Dataset& ds = scene.dataset;
  ds.name = "Resistance";
  ds.unit = "Ω";
  ds.key_kind = KeyKind::element;
  ds.truncated = network.truncated;
  for (const ResEdge& e : network.edges) {
    (void)add_value(ds, e.a + " " + e.b, e.ohms);
  }
  fit_range(ds);
  const ColorMap map = heat_map();
  const NetGeometry geometry(mesh, editor, window, options);
  const auto where = endpoints(editor, network, ext_nodes);
  std::size_t unplaced = 0;
  for (std::size_t v = 0; v < ds.values.size(); ++v) {
    const ResEdge& e = network.edges[v];
    const auto a = where.find(e.a);
    const auto b = where.find(e.b);
    if (a == where.end() || b == where.end()) {
      ++unplaced;
      continue;
    }
    if (scene.edges.size() >= options.limits.max_edges) {
      scene.truncated = true;
      break;
    }
    detail::push_edge(scene, geometry.point(a->second.location, a->second.type),
                      geometry.point(b->second.location, b->second.type), color_of(map, e.ohms, ds.min, ds.max),
                      e.ohms, ds.unit, v);
  }
  scene.legend = make_legend(ds, map, detail::kDefaultTicks);
  if (network.malformed > 0) {
    add_notice(scene, std::to_string(network.malformed) + " malformed records were skipped.");
  }
  detail::finish_notices(scene, geometry.has_cell(), unplaced, "resistors name a node with no position");
  return scene;
}

}  // namespace hefesto::view3d::overlay

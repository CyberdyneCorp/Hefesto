// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Analysis networks (capability reliability-ir-drop, "Power-grid network
// extraction"; design D6): yank_net and build_network of the extresist area
// with `geometry` (no construction-time reductions) and hook R1's
// `record_rectangles`; reduce() is never called, so no simplification,
// Elmore pruning or output happens and the user's extresist settings are
// untouched. Resistances become Ω as (double) r_mΩ / 1000, coordinates µm
// with the cell's scale.
//
// Owner: NETWORK.

#include <algorithm>
#include <string>
#include <utility>

#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::reliability {

namespace {

diag::Diagnostic build_error(std::string_view net, std::string text) {
  return diag::make_native(codes::kNetBuild, "net " + std::string{net} + ": " + std::move(text));
}

RectUm to_um(const db::Rect& r, double scale) {
  return RectUm{r.x0 * scale, r.y0 * scale, r.x1 * scale, r.y1 * scale};
}

AnalysisResistor to_resistor(const extresist::NetResistor& r, const BuildOptions& options) {
  AnalysisResistor out;
  out.a = r.a;
  out.b = r.b;
  out.ohms = r.resistance / 1000.0;
  out.type = r.type;
  out.cut = options.technology->is_contact(r.type);
  if (out.cut) {
    out.cuts_x = r.width;
    out.cuts_y = r.centerline;
  } else {
    out.width_um = r.width * options.um_per_unit;
  }
  if (r.source_rect) {
    out.rect = to_um(*r.source_rect, options.um_per_unit);
  }
  return out;
}

std::string terminal_name(std::size_t t) {
  return t == 2 ? std::string{"s"} : t == 3 ? std::string{"d"} : "t" + std::to_string(t - 2);
}

void add_terminal(const extresist::NetDevice& device, std::size_t node, std::size_t t, const BuildOptions& options,
                  AnalysisNetwork& out) {
  const auto seen = std::find_if(out.loads.begin(), out.loads.end(),
                                 [&](const LoadPoint& l) { return l.node == node && l.device == device.name; });
  if (seen != out.loads.end()) {
    seen->terminals.push_back(terminal_name(t));
    return;
  }
  LoadPoint load;
  load.device = device.name;
  load.node = node;
  load.model = device.model;
  load.width_um = device.width * options.um_per_unit;
  load.terminals.push_back(terminal_name(t));
  out.loads.push_back(std::move(load));
}

void add_device_loads(const extresist::Network& network, const BuildOptions& options, AnalysisNetwork& out) {
  for (std::size_t i = 0; i < network.input_devices.size() && i < options.devices.devices.size(); ++i) {
    const auto& layout = network.input_devices[i];
    if (!layout || *layout >= network.devices.size()) {
      continue;
    }
    const std::vector<std::size_t>& terminals = network.devices[*layout].terminals;
    for (std::size_t t = 2; t < terminals.size(); ++t) {  // the S/D terminals
      if (terminals[t] != extresist::kNoNode) {
        add_terminal(options.devices.devices[i], terminals[t], t, options, out);
      }
    }
  }
}

void add_black_box_loads(const extresist::Network& network, const BuildOptions& options, AnalysisNetwork& out) {
  for (const BlackBoxPort& port : options.black_boxes) {
    for (std::size_t n = 0; n < network.nodes.size(); ++n) {
      const db::Point p = network.nodes[n].location;
      if (p.x >= port.rect.x0 && p.x <= port.rect.x1 && p.y >= port.rect.y0 && p.y <= port.rect.y1) {
        LoadPoint load;
        load.device = port.name;
        load.node = n;
        load.black_box = true;
        out.loads.push_back(std::move(load));
        break;
      }
    }
  }
}

/// extresist-network "Path resistance and capacitance distribution": each
/// node's area (NetNode::cap before reduce()) times C / sum of the areas;
/// nothing is distributed when no node has an area.
void distribute_capacitance(const extresist::Network& network, double net_cap_f, AnalysisNetwork& out) {
  double area = 0.0;
  for (const extresist::NetNode& n : network.nodes) {
    area += n.cap;
  }
  if (!(area > 0.0) || !(net_cap_f > 0.0)) {
    return;
  }
  for (std::size_t k = 0; k < out.nodes.size(); ++k) {
    out.nodes[k].cap_f = network.nodes[k].cap * (net_cap_f / area);
  }
}

}  // namespace

diag::Outcome<AnalysisNetwork> to_analysis(const extresist::Network& network, std::string_view net,
                                           const BuildOptions& options) {
  if (network.nodes.size() > options.limits.network_nodes ||
      network.resistors.size() > options.limits.network_resistors) {
    return diag::make_native(codes::kLimitNetwork,
                             "net " + std::string{net} + ": the analysis network has " +
                                 std::to_string(network.nodes.size()) + " nodes and " +
                                 std::to_string(network.resistors.size()) + " resistors; the limit is " +
                                 std::to_string(options.limits.network_nodes) + " of each");
  }
  AnalysisNetwork out;
  out.net = std::string{net};
  for (std::size_t k = 0; k < network.nodes.size(); ++k) {
    const db::Point p = network.nodes[k].location;
    out.nodes.push_back(AnalysisNode{out.net + ".n" + std::to_string(k), p.x * options.um_per_unit,
                                     p.y * options.um_per_unit, 0.0});
  }
  distribute_capacitance(network, options.net_cap_f, out);
  for (const extresist::NetResistor& r : network.resistors) {
    if (r.a >= network.nodes.size() || r.b >= network.nodes.size()) {
      return build_error(net, "a resistor of the network has no end node");
    }
    out.resistors.push_back(to_resistor(r, options));
  }
  add_device_loads(network, options, out);
  add_black_box_loads(network, options, out);
  return out;
}

diag::Outcome<AnalysisNetwork> build_network(const db::CellDef& cell, const NetStart& start,
                                             const BuildOptions& options) {
  if (options.technology == nullptr || options.style == nullptr) {
    return build_error(start.net, "no technology or extract style");
  }
  extresist::YankRequest request;
  request.area = db::Rect{start.at.x - 2, start.at.y - 2, start.at.x + 2, start.at.y + 2};
  request.start_types = options.technology->connects_to(start.type);
  request.magic_compat = options.magic_compat;
  auto geometry = extresist::yank_net(cell, *options.technology, request);
  if (!geometry.ok()) {
    return build_error(start.net, geometry.error().text);
  }
  extresist::BuildInput input;
  input.technology = options.technology;
  input.cif = options.cif;
  input.start = start.at;
  // The start is a drive point (a supply source), never a device terminal.
  input.driver = extresist::NetDriver{start.at, start.type, true};
  for (const BlackBoxPort& port : options.black_boxes) {
    input.ports.push_back(extresist::NetPort{port.name, port.rect, port.type, true});
  }
  for (const BlackBoxPort& port : options.source_ports) {
    input.ports.push_back(extresist::NetPort{port.name, port.rect, port.type, true});
  }
  input.geometry = true;
  input.record_rectangles = true;
  input.magic_compat = options.magic_compat;
  auto built = extresist::build_network(geometry.value(), *options.style, options.devices, input);
  if (!built.ok()) {
    return build_error(start.net, built.error().text);
  }
  if (built.value().failed || built.value().nodes.empty()) {
    const auto& messages = built.value().messages;
    return build_error(start.net, messages.empty() ? std::string{"no geometry at the start point"} : messages.front());
  }
  return to_analysis(built.value(), start.net, options);
}

std::optional<std::size_t> find_node(const AnalysisNetwork& network, const RectUm& rect) {
  std::optional<std::size_t> nearest;
  double best = 0.0;
  const double cx = (rect.x1 + rect.x2) / 2.0;
  const double cy = (rect.y1 + rect.y2) / 2.0;
  for (std::size_t k = 0; k < network.nodes.size(); ++k) {
    const AnalysisNode& n = network.nodes[k];
    if (n.x_um >= rect.x1 && n.x_um <= rect.x2 && n.y_um >= rect.y1 && n.y_um <= rect.y2) {
      return k;
    }
    const double d = (n.x_um - cx) * (n.x_um - cx) + (n.y_um - cy) * (n.y_um - cy);
    if (!nearest || d < best) {
      nearest = k;
      best = d;
    }
  }
  return nearest;
}

std::shared_ptr<const AnalysisNetwork> NetworkCache::find(const NetworkKey& key) const {
  const std::lock_guard lock(mutex_);
  const auto it = entries_.find(key);
  if (it == entries_.end()) {
    return nullptr;
  }
  ++hits_;
  return it->second;
}

void NetworkCache::put(const NetworkKey& key, std::shared_ptr<const AnalysisNetwork> network) {
  const std::lock_guard lock(mutex_);
  std::erase_if(entries_, [&](const auto& entry) {
    const NetworkKey& k = entry.first;
    return k.cell == key.cell && k.net == key.net && k.style == key.style && k.digest != key.digest;
  });
  entries_[key] = std::move(network);
}

void NetworkCache::invalidate_cell(std::string_view cell) {
  const std::lock_guard lock(mutex_);
  std::erase_if(entries_, [&](const auto& entry) { return entry.first.cell == cell; });
}

void NetworkCache::clear() {
  const std::lock_guard lock(mutex_);
  entries_.clear();
}

std::size_t NetworkCache::size() const {
  const std::lock_guard lock(mutex_);
  return entries_.size();
}

std::size_t NetworkCache::hits() const {
  const std::lock_guard lock(mutex_);
  return hits_;
}

}  // namespace hefesto::reliability

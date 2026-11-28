// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// from_netlist (netlist/sim/writer.hpp): the visit data ext2sim reads, taken
// from a flattened extflat::Netlist.
//
// The values EFVisitNodes and EFVisitDevs pass (node capacitance, lumped
// resistance, area/perimeter and attributes; device L, W, values and scale;
// EFScale and EFTech) are the fields EXTFLAT keeps on extflat's records.
//
// Owner: SIM (design D3).

#include <algorithm>
#include <string>
#include <unordered_map>
#include <utility>

#include "hefesto/netlist/sim/writer.hpp"

namespace hefesto::netlist::sim {

namespace {

HierName split(const std::string& name) {
  HierName parts;
  parts.reserve(static_cast<std::size_t>(std::count(name.begin(), name.end(), '/')) + 1);
  std::size_t start = 0;
  while (true) {
    const std::size_t slash = name.find('/', start);
    parts.push_back(name.substr(start, slash == std::string::npos ? std::string::npos : slash - start));
    if (slash == std::string::npos) {
      return parts;
    }
    start = slash + 1;
  }
}

std::string joined(const HierName& name) {
  std::string out;
  for (const std::string& part : name) {
    if (!out.empty()) {
      out += '/';
    }
    out += part;
  }
  return out;
}

using NodeIndex = std::unordered_map<std::string, std::size_t>;

// EFHNIsGlob, the non-Tcl test: the leaf component ends in `!`.
bool is_global(const HierName& name) {
  return !name.empty() && !name.back().empty() && name.back().back() == '!';
}

void node_values(const extflat::FlatNode& flat, SimNode& node) {
  node.cap = static_cast<double>(flat.cap);
  node.resist = flat.resistance;
  node.attributes = flat.attributes;
  for (const auto& [area, perim] : flat.area_perim) {
    node.area_perim.push_back(AreaPerim{area, perim});
  }
}

SimNode node_of(const extflat::FlatNode& flat) {
  SimNode node;
  for (const std::vector<std::string>& name : flat.names) {
    node.names.push_back(NodeName{name, is_global(name)});
  }
  if (node.names.empty()) {
    const HierName name = split(flat.name);
    node.names.push_back(NodeName{name, is_global(name)});
  }
  node.location = flat.location;
  node.layer = flat.layer;
  node_values(flat, node);
  return node;
}

std::optional<std::size_t> find(const NodeIndex& index, const std::string& name) {
  const auto it = index.find(name);
  return it == index.end() ? std::nullopt : std::optional<std::size_t>{it->second};
}

std::string attribute_text(const std::vector<std::string>& attributes) {
  std::string text;
  for (const std::string& attr : attributes) {
    text += (text.empty() ? "" : ",") + attr;
  }
  return text;
}

std::vector<AreaPerim> area_perim(const std::vector<std::pair<std::int32_t, std::int32_t>>& pairs) {
  std::vector<AreaPerim> out;
  out.reserve(pairs.size());
  for (const auto& [area, perim] : pairs) {
    out.push_back(AreaPerim{area, perim});
  }
  return out;
}

void device_values(const extflat::FlatDevice& flat, SimDevice& device) {
  device.length = flat.length;
  device.width = flat.width;
  device.resistance = static_cast<double>(flat.res);
  device.capacitance = static_cast<double>(flat.cap);
  device.scale = flat.scale;
}

void netlist_values(const extflat::Netlist& flat, SimInput& input) {
  input.scale = flat.scale;
  input.tech = flat.tech.value_or(std::string{});
  input.style_matched = flat.style.has_value();
}

// The device's strings move out of `flat`, which the caller drops.
SimDevice device_of(extflat::FlatDevice& flat, const NodeIndex& index) {
  SimDevice device;
  device.device_class = device_class(flat.device_class).value_or(DeviceClass::subckt);
  device.type = std::move(flat.model);
  device.lower_left = db::Point{flat.area.x0, flat.area.y0};
  device.prefix = std::move(flat.hier_prefix);
  device.terminals.reserve(flat.terminals.size());
  for (extflat::FlatTerminal& term : flat.terminals) {
    device.terminals.push_back(SimTerminal{find(index, term.node), attribute_text(term.attributes),
                                           std::move(term.local_node), area_perim(term.local_area_perim)});
  }
  if (!flat.substrate.empty()) {
    const HierName parts = split(flat.substrate);
    device.substrate = SimDevice::Substrate{parts.back(), find(index, flat.substrate), flat.substrate,
                                            area_perim(flat.substrate_area_perim)};
  }
  device_values(flat, device);
  return device;
}

}  // namespace

SimInput from_netlist(extflat::Netlist netlist) {
  SimInput input;
  netlist_values(netlist, input);
  NodeIndex index;
  netlist.visit_nodes([&](const extflat::FlatNode& flat) {
    const std::size_t at = input.nodes.size();
    input.nodes.push_back(node_of(flat));
    index.emplace(flat.name, at);
    for (const NodeName& name : input.nodes.back().names) {
      index.emplace(joined(name.name), at);
    }
  });
  input.devices.reserve(netlist.devices.size());
  for (extflat::FlatDevice& flat : netlist.devices) {
    input.devices.push_back(device_of(flat, index));
  }
  input.caps.reserve(netlist.caps.size());
  for (extflat::FlatCap& cap : netlist.caps) {
    input.caps.push_back(SimCap{std::move(cap.a), std::move(cap.b), cap.cap});
  }
  input.resists.reserve(netlist.resists.size());
  for (extflat::FlatResist& resist : netlist.resists) {
    input.resists.push_back(
        SimResist{std::move(resist.a), std::move(resist.b), static_cast<float>(resist.resistance)});
  }
  return input;
}

}  // namespace hefesto::netlist::sim

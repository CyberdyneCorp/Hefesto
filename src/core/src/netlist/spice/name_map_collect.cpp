// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The name-map entries of a SPICE write (netlist::spice::render_with_map;
// Q-LVS-33 (a); openspec/changes/m9-lvs-simulation design.md D4, D16):
// - one net entry per node the write gave a SPICE name (nodeSpiceName),
//   with that name, the node's canonical hierarchical name and its location
//   point and layer (efnode_loc, inside the node);
// - one device entry per device line, named by the line's first word
//   (`M1000`, `XR0`, the `B` half of a resistor tee), with the device's
//   instance path and its location in its own cell;
// - one resistor entry per explicit `.res.ext` resistor line (M9 R7,
//   SIMLAYOUT), with its two nodes' SPICE names.
// Collecting reads the writer's state after the lines are written and never
// changes the text.
//
// Owner: MAPS.

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "netlist/spice/flat_writer.hpp"

namespace hefesto::netlist::spice::detail {

namespace {

std::string joined(const std::vector<std::string>& components) {
  std::string text;
  for (const std::string& part : components) {
    text += (text.empty() ? "" : "/") + part;
  }
  return text;
}

// The first word of each line of `text` that starts an element (not a
// continuation `+`, not a comment `*` or `;`).
std::vector<std::string> element_names(std::string_view text) {
  std::vector<std::string> names;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    const std::string_view line = text.substr(0, end);
    if (!line.empty() && line.front() != '+' && line.front() != '*' && line.front() != ';') {
      names.emplace_back(line.substr(0, line.find_first_of(" \t")));
    }
    if (end == std::string_view::npos) {
      break;
    }
    text.remove_prefix(end + 1);
  }
  return names;
}

}  // namespace

void FlatWriter::collect_nets() {
  for (std::size_t i = 0; i < in.nodes.size(); ++i) {
    const std::optional<std::string>& name = clients[i].spice_name;
    if (!name) {
      continue;
    }
    const InputNode& node = in.nodes[i];
    map->nets.push_back(NetEntry{*name, joined(node.name), map_scope, LayoutPoint{{}, node.location, node.layer}});
  }
}

void FlatWriter::collect_device(std::size_t index, std::size_t start) {
  const InputDevice& dev = devices[index];
  const db::Point where{dev.local_rect.x0, dev.local_rect.y0};
  for (std::string& name : element_names(std::string_view{out}.substr(start))) {
    map->devices.push_back(DeviceEntry{std::move(name), dev.prefix, map_scope, LayoutPoint{dev.prefix, where, {}}});
  }
}

void FlatWriter::collect_resistor(std::string name, std::string node1, std::string node2) {
  map->resistors.push_back(ResistorEntry{std::move(name), map_scope, std::move(node1), std::move(node2)});
}

}  // namespace hefesto::netlist::spice::detail

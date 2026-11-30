// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// NetlistResult::names: the name map of a schematic netlist (Q-LVS-33 (a);
// openspec/changes/m9-lvs-simulation design.md D4, "Area contracts" MAPS;
// capability schematic-netlisting "In-process netlisting"). Written from
// the specs (M8 clean room).
//
// - Nets: per schematic level, each net bit as the netlist writes it
//   (net_text: the `#` of an unnamed net removed, buses expanded, `[`/`]`
//   replaced), with the net's schematic name and the first wire carrying
//   it, or the first instance touching it when no wire does.
// - Devices: each element line's first field (after post-processing of the
//   element alone, so a vector instance gives one entry per bit) with its
//   instance.
// Nothing here changes the netlist text; the bus expansion of the map takes
// from a budget of its own.
//
// Owner: MAPS.

#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "schem/net/netlist_run.hpp"

namespace hefesto::schem::detail {

namespace {

std::vector<std::string> split_bits(std::string_view text) {
  std::vector<std::string> bits;
  while (!text.empty()) {
    const std::size_t comma = text.find(',');
    if (comma != 0) {
      bits.emplace_back(text.substr(0, comma));
    }
    if (comma == std::string_view::npos) {
      break;
    }
    text.remove_prefix(comma + 1);
  }
  return bits;
}

std::string_view first_field(std::string_view line) {
  const std::size_t start = line.find_first_not_of(" \t");
  if (start == std::string_view::npos) {
    return {};
  }
  line.remove_prefix(start);
  return line.substr(0, line.find_first_of(" \t"));
}

// The origin of each net of a level: its first wire, else the first
// instance with a pin on it.
std::map<std::string, netlist::SchematicRef, std::less<>> net_origins(const Level& level) {
  std::map<std::string, netlist::SchematicRef, std::less<>> origins;
  const std::string path = level.document->path.generic_string();
  const NetNaming& naming = level.naming;
  for (std::size_t w = 0; w < naming.wire_nets.size(); ++w) {
    if (!naming.wire_nets[w].empty()) {
      origins.try_emplace(naming.wire_nets[w], netlist::SchematicRef{path, ObjectRef{ObjectKind::wire, w}});
    }
  }
  // pin_nets follows level.instances; the reference is the document index.
  for (std::size_t i = 0; i < naming.pin_nets.size() && i < level.instances.size(); ++i) {
    const std::size_t index = level.instances[i].index;
    for (const std::string& net : naming.pin_nets[i]) {
      if (!net.empty()) {
        origins.try_emplace(net, netlist::SchematicRef{path, ObjectRef{ObjectKind::instance, index}});
      }
    }
  }
  return origins;
}

}  // namespace

void NetlistRun::record_net_names(const Level& level) {
  for (auto& [net, origin] : net_origins(level)) {
    const std::string text = net_text(net, level.naming, options_.bus_replacement_char, &names_budget_);
    const std::string name = net_name(net, options_.bus_replacement_char);
    for (std::string& bit : split_bits(text)) {
      map_nets_.push_back(netlist::NetEntry{std::move(bit), name, map_scope_, origin});
    }
  }
}

void NetlistRun::note_element(const Level& level, const Placed& instance, std::size_t chunks_before) {
  if (chunks_.size() == chunks_before) {
    return;  // an empty element writes nothing
  }
  map_elements_.push_back(ElementOrigin{
      chunks_before, map_scope_,
      netlist::SchematicRef{level.document->path.generic_string(), ObjectRef{ObjectKind::instance, instance.index}}});
}

void NetlistRun::finish_names() {
  // With `hierarchy flat` the definitions' bodies are expanded with
  // `_<path>` names: only the top level's own entries describe the text.
  const bool flat = options_.hierarchy == Hierarchy::flat;
  std::vector<netlist::NetEntry> nets;
  for (netlist::NetEntry& entry : map_nets_) {
    if (!flat || entry.hier_path.empty()) {
      nets.push_back(std::move(entry));
    }
  }
  std::vector<netlist::DeviceEntry> devices;
  for (const ElementOrigin& origin : map_elements_) {
    if (flat && !origin.scope.empty()) {
      continue;
    }
    const auto lines = postprocess(std::span<const NetlistChunk>{&chunks_[origin.chunk], 1}, compat_, nullptr,
                                   &names_budget_);
    for (const ProcessedLine& line : lines) {
      const std::string_view name = first_field(line.text);
      if (line.architecture_code || name.empty() || name.front() == '*' || name.front() == '.') {
        continue;
      }
      devices.push_back(netlist::DeviceEntry{std::string{name}, {}, origin.scope, origin.instance});
    }
  }
  result_.names = netlist::NameMap::make(std::move(nets), std::move(devices));
}

}  // namespace hefesto::schem::detail

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Schematic symbols for blocks (hefesto/digital/export/symbol.hpp;
// digital-flow-mixed-signal "Schematic symbols for blocks").
//
// Owner: MIXED.

#include "hefesto/digital/export/symbol.hpp"

#include <array>
#include <optional>
#include <set>
#include <string>

#include "digital/export/bus.hpp"

namespace hefesto::digital::macro {

namespace {

// Pin groups in symbol order: left, right (outputs, then inouts and analog), top, bottom.
enum Group : std::uint8_t { kInputs, kOutputs, kOthers, kPower, kGround, kGroups };

Group group_of(const Port& port) noexcept {
  if (port.use == db::PortUse::power) {
    return kPower;
  }
  if (port.use == db::PortUse::ground) {
    return kGround;
  }
  if (port.use == db::PortUse::analog) {
    return kOthers;
  }
  if (port.port_class == db::PortClass::input) {
    return kInputs;
  }
  return port.port_class == db::PortClass::output ? kOutputs : kOthers;
}

constexpr std::array<PinSide, kGroups> kSides = {PinSide::left, PinSide::right, PinSide::right, PinSide::top,
                                                  PinSide::bottom};

}  // namespace

std::string_view pin_side_name(PinSide side) noexcept {
  switch (side) {
    case PinSide::left:
      return "left";
    case PinSide::right:
      return "right";
    case PinSide::top:
      return "top";
    case PinSide::bottom:
      return "bottom";
  }
  return "left";
}

namespace {

// "X@name @p1 @p2 ... <block>", in the call order when known, else port order.
std::string netlist_template(const std::string& block, const std::vector<Port>& ports,
                             const std::vector<std::string>& call_order) {
  std::string out = "X@name";
  if (call_order.empty()) {
    for (const Port& p : ports) {
      out += " @" + p.name;
    }
  } else {
    for (const std::string& port : call_order) {
      out += " @" + port;
    }
  }
  return out + " " + block;
}

}  // namespace

Symbol make_symbol(std::string_view block, const std::vector<Port>& ports, const std::vector<std::string>& call_order) {
  const auto buses = detail::signal_buses(ports);
  std::array<std::vector<SymbolPin>, kGroups> groups;
  std::set<std::string> written;
  for (const Port& p : ports) {  // port index order: a bus pin takes the place of its lowest index
    const Group g = group_of(p);
    const auto bit = detail::is_supply(p.use) ? std::nullopt : detail::bus_bit(p.name);
    const auto bus = bit ? buses.find(bit->first) : buses.end();
    if (bus == buses.end() || !detail::contiguous(bus->second)) {
      groups[g].push_back(SymbolPin{p.name, kSides[g], false});
    } else if (written.insert(bit->first).second) {
      const auto [msb, lsb] = detail::bus_range(bus->second);
      groups[g].push_back(
          SymbolPin{bit->first + "[" + std::to_string(msb) + ":" + std::to_string(lsb) + "]", kSides[g], true});
    }
  }
  Symbol symbol;
  symbol.block = std::string{block};
  for (auto& group : groups) {
    symbol.pins.insert(symbol.pins.end(), group.begin(), group.end());
  }
  symbol.netlist_template = netlist_template(symbol.block, ports, call_order);
  return symbol;
}

}  // namespace hefesto::digital::macro

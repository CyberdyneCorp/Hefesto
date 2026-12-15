// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Bus bits of cell ports, shared by the Verilog black box (export.cpp) and
// the schematic symbol (symbol.cpp): `name[i]` / `name<i>` ports grouped by
// base name; a group is one bus when its indices form a contiguous range and
// all its bits have the same direction.
//
// Owner: MIXED.

#pragma once

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/digital/export/export.hpp"

namespace hefesto::digital::macro::detail {

inline bool is_supply(db::PortUse use) noexcept {
  return use == db::PortUse::power || use == db::PortUse::ground;
}

// "name[3]" / "name<3>" -> ("name", 3).
inline std::optional<std::pair<std::string, long>> bus_bit(const std::string& name) {
  if (name.size() < 4) {
    return std::nullopt;
  }
  const char close = name.back();
  const char open = close == ']' ? '[' : (close == '>' ? '<' : '\0');
  const std::size_t at = open == '\0' ? std::string::npos : name.rfind(open);
  if (at == std::string::npos || at == 0 || at + 2 > name.size() - 1) {
    return std::nullopt;
  }
  const std::string digits = name.substr(at + 1, name.size() - at - 2);
  if (digits.empty() || digits.size() > 9 ||
      !std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; })) {
    return std::nullopt;
  }
  return std::pair{name.substr(0, at), std::stol(digits)};
}

struct Bus {
  std::vector<std::pair<long, const Port*>> bits;
};

inline bool contiguous(const Bus& bus) {
  std::set<long> indices;
  std::set<db::PortClass> classes;
  for (const auto& [index, port] : bus.bits) {
    indices.insert(index);
    classes.insert(port->port_class);
  }
  return indices.size() == bus.bits.size() && classes.size() == 1 &&
         *indices.rbegin() - *indices.begin() + 1 == static_cast<long>(indices.size());
}

/// (msb, lsb) of a bus.
inline std::pair<long, long> bus_range(const Bus& bus) {
  long msb = bus.bits.front().first;
  long lsb = msb;
  for (const auto& b : bus.bits) {
    msb = std::max(msb, b.first);
    lsb = std::min(lsb, b.first);
  }
  return {msb, lsb};
}

/// The non-supply bus groups of `ports` by base name.
inline std::map<std::string, Bus> signal_buses(const std::vector<Port>& ports) {
  std::map<std::string, Bus> buses;
  for (const Port& p : ports) {
    if (const auto bit = bus_bit(p.name); bit && !is_supply(p.use)) {
      buses[bit->first].bits.emplace_back(bit->second, &p);
    }
  }
  return buses;
}

}  // namespace hefesto::digital::macro::detail

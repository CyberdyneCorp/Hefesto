// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Schematic symbols for blocks (capability digital-flow-mixed-signal
// "Schematic symbols for blocks"; decision P-12; tasks.md 12.3). One pin per
// block port: inputs on the left; outputs on the right, then inouts and
// analog pins below them; power pins on top and ground pins at the bottom;
// each group in port index order. Ports `name[i]` / `name<i>` with a
// contiguous index range and one direction become one bus pin
// `name[msb:lsb]` at the place of their lowest port index; other bits stay
// individual pins. The netlist template writes a subcircuit call whose port
// order is the black-box order of "LVS with black-boxed blocks". The symbol
// is a data model for the built-in schematic editor; nothing here draws.
// Native: no magic-compat branch (design D5).
//
// Owner: MIXED.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/digital/export/export.hpp"

namespace hefesto::digital::macro {

enum class PinSide : std::uint8_t { left, right, top, bottom };

[[nodiscard]] std::string_view pin_side_name(PinSide side) noexcept;

struct SymbolPin {
  std::string name;  // "y" or "data[7:0]"
  PinSide side = PinSide::left;
  bool bus = false;
  friend bool operator==(const SymbolPin&, const SymbolPin&) = default;
};

struct Symbol {
  std::string block;
  std::vector<SymbolPin> pins;  // left, right, top, bottom; each side top to bottom / left to right
  /// "X@name <port 1> ... <port n> <block>": the call, one `@<port>` net
  /// placeholder per port in black-box order.
  std::string netlist_template;
};

/// The symbol of `block` from its ports (port index order) and the
/// black-box port order of its subcircuit call (`call_order`; empty: port
/// index order).
[[nodiscard]] Symbol make_symbol(std::string_view block, const std::vector<Port>& ports,
                                 const std::vector<std::string>& call_order = {});

}  // namespace hefesto::digital::macro

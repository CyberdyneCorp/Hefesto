// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Companion Verilog views (design D7; Q-TAPEOUT-29, -157): the black-box
// module and the gate-level power-pin check (LVS Verilog reader, read only).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/views/verilog.hpp"

#include <algorithm>
#include <charconv>
#include <map>
#include <set>
#include <utility>

#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "hefesto/tapeout/shuttle/package/codes.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;

/// One declared port: a scalar or a collapsed bus.
struct Declared {
  std::string base;
  std::set<int> bits;  // empty for a scalar
  std::optional<PortDirection> direction;
  bool power = false;
  bool scalar = false;
};

/// `name` split into its base and bit index ("ua[3]" -> "ua", 3).
std::pair<std::string, std::optional<int>> split_bit(const std::string& name) {
  if (name.size() < 4 || name.back() != ']') {
    return {name, std::nullopt};
  }
  const std::size_t open = name.rfind('[');
  if (open == std::string::npos || open == 0) {
    return {name, std::nullopt};
  }
  int bit = 0;
  const char* first = name.data() + open + 1;
  const char* last = name.data() + name.size() - 1;
  const auto [end, ec] = std::from_chars(first, last, bit);
  if (ec != std::errc{} || end != last || bit < 0) {
    return {name, std::nullopt};
  }
  return {name.substr(0, open), bit};
}

void merge_port(std::map<std::string, Declared>& ports, const LayoutPort& port) {
  auto [base, bit] = split_bit(port.name);
  Declared& d = ports[base];
  if (d.base.empty()) {
    d.base = base;
    d.direction = port.direction;
    d.power = port.power;
    d.scalar = !bit.has_value();
  }
  if (!port.direction) {
    d.direction.reset();
  }
  if (bit) {
    d.bits.insert(*bit);
  }
}

/// The bits missing from 0 to the highest bit of a bus ("ua[1], ua[2]").
std::string missing_bits(const Declared& d) {
  std::string missing;
  const int high = d.bits.empty() ? -1 : *d.bits.rbegin();
  for (int i = 0; i <= high; ++i) {
    if (!d.bits.contains(i)) {
      missing += (missing.empty() ? "" : ", ") + d.base + "[" + std::to_string(i) + "]";
    }
  }
  return missing;
}

std::string_view direction_word(const std::optional<PortDirection>& direction) {
  if (!direction) {
    return "inout ";
  }
  switch (*direction) {
    case PortDirection::input:
      return "input ";
    case PortDirection::output:
      return "output";
    case PortDirection::inout:
      break;
  }
  return "inout ";
}

std::string range_of(const Declared& d) {
  if (d.bits.empty()) {
    return "     ";
  }
  return "[" + std::to_string(*d.bits.rbegin()) + ":0]";
}

/// Template ports first in template order, then signals by name, then
/// power pins by name (Q-TAPEOUT-29 (a)).
std::vector<const Declared*> ordered(const std::map<std::string, Declared>& ports,
                                     std::span<const std::string> template_order) {
  std::vector<const Declared*> out;
  std::set<std::string> placed;
  for (const std::string& name : template_order) {
    if (auto it = ports.find(name); it != ports.end() && placed.insert(name).second) {
      out.push_back(&it->second);
    }
  }
  for (const bool power : {false, true}) {
    for (const auto& [name, d] : ports) {
      if (d.power == power && !placed.contains(name)) {
        out.push_back(&d);
      }
    }
  }
  return out;
}

std::string declaration(const Declared& d, bool last) {
  std::string range = range_of(d);
  range.resize(std::max<std::size_t>(range.size(), 5), ' ');
  return "    " + std::string{direction_word(d.direction)} + " wire " + range + " " + d.base + (last ? "\n" : ",\n");
}

}  // namespace

diag::Outcome<VerilogText> write_verilog_blackbox(std::string_view module_name, std::span<const LayoutPort> ports,
                                                  std::span<const std::string> template_order) {
  std::map<std::string, Declared> declared;
  for (const LayoutPort& port : ports) {
    merge_port(declared, port);
  }
  VerilogText out;
  for (const auto& [name, d] : declared) {
    if (!d.scalar) {
      if (const std::string missing = missing_bits(d); !missing.empty()) {
        return diag::make(codes::kBusBits, "bus " + name + " of " + std::string{module_name} +
                                               " has missing bits: " + missing + " (Q-TAPEOUT-29)");
      }
    }
    if (!d.direction) {
      out.warnings.push_back(diag::make_native(
          codes::kPortNoClass, "port " + name + " of " + std::string{module_name} + " has no class; written inout"));
    }
  }
  const std::vector<const Declared*> list = ordered(declared, template_order);
  out.text = "// Black-box module written by Hefesto shuttle export (Q-TAPEOUT-29).\n`default_nettype none\n\n";
  out.text += "module " + std::string{module_name} + " (\n";
  for (std::size_t i = 0; i < list.size(); ++i) {
    out.text += declaration(*list[i], i + 1 == list.size());
  }
  out.text += ");\nendmodule\n";
  return out;
}

diag::Outcome<diag::Done> check_gl_power_pins(std::string_view netlist_text, std::string_view top,
                                              std::span<const PowerPin> pins) {
  lvs::NetlistDb db;
  lvs::ReadOptions options;
  options.netgen_compat = false;
  // The programs read gate-level netlists with their power pins enabled.
  const std::string text = "`define USE_POWER_PINS\n" + std::string{netlist_text};
  auto read = lvs::read_netlist(db, lvs::Source{std::string{top} + ".v", text}, lvs::Format::verilog, options);
  if (!read) {
    return diag::make(codes::kGlUnreadable, "gate-level netlist of " + std::string{top} + ": " + read.error().text);
  }
  const auto cell = db.find_cell_exact(top, db.cells.at(read.value()).file);
  if (!cell) {
    return diag::make(codes::kGlUnreadable, "the gate-level netlist has no module " + std::string{top});
  }
  std::set<std::string> names;
  for (const lvs::Port& port : db.cells.at(*cell).ports) {
    names.insert(port.name);
  }
  std::string missing;
  for (const PowerPin& pin : pins) {
    if (!pin.optional && !names.contains(pin.name)) {
      missing += (missing.empty() ? "" : ", ") + pin.name;
    }
  }
  if (!missing.empty()) {
    return diag::make(codes::kGlPowerPins, "module " + std::string{top} + " of the gate-level netlist lacks power pins: " +
                                               missing);
  }
  return diag::Done{};
}

}  // namespace hefesto::tapeout::shuttle

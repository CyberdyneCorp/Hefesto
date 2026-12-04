// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the LEF summary and pin mapping (tasks.md 4.5 replaces
// them).
//
// Owner: IMPORT.

#include "hefesto/digital/block/pins/pins.hpp"

#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

std::string_view direction_name(PinDirection /*d*/) noexcept {
  return "";
}

std::string_view use_name(PinUse /*u*/) noexcept {
  return "";
}

const LefPin* LefMacro::pin(std::string_view pin_name) const {
  for (const auto& p : pins) {
    if (p.name == pin_name) {
      return &p;
    }
  }
  return nullptr;
}

const LefMacro* LefSummary::macro(std::string_view name) const {
  for (const auto& m : macros) {
    if (m.name == name) {
      return &m;
    }
  }
  return nullptr;
}

diag::Outcome<LefSummary> scan_lef(std::string_view /*text*/, const Limits& /*limits*/) {
  return not_implemented("digital::scan_lef");
}

std::string canonical_pin_name(std::string_view name) {
  return std::string{name};
}

std::string swap_brackets(std::string_view name) {
  return std::string{name};
}

const PinMapEntry* PinMap::find(std::string_view lef_name) const {
  for (const auto& p : pins) {
    if (p.lef_name == lef_name) {
      return &p;
    }
  }
  return nullptr;
}

PinMap map_pins(const LefMacro& /*macro*/, const GdsLabels& /*labels*/, bool /*full*/) {
  PinMap map;
  map.warnings.push_back(not_implemented("digital::map_pins"));
  return map;
}

}  // namespace hefesto::digital

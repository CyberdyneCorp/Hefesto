// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// LibreLane PDN_MACRO_CONNECTIONS entries (digital-flow-mixed-signal
// "Supply hookup"; Q-DIGITAL-31): a block's supply pins in LEF (port
// index) order, power paired with ground by their order, the fixed escape
// set and the entry order. Native: no magic-compat difference.
//
// Owner: PLACE (m10-digital-flow round 1, task 5.4).

#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::digital::supply_detail {

/// A block's supply pins: port names of `USE POWER` and `USE GROUND`, each
/// once, in port index order (ties in label order).
struct SupplyPins {
  std::vector<std::string> power;
  std::vector<std::string> ground;

  [[nodiscard]] bool contains(std::string_view pin) const;
  friend bool operator==(const SupplyPins&, const SupplyPins&) = default;
};

[[nodiscard]] SupplyPins supply_pins(const db::CellDef& block);

/// `^<name>$` with each of `\ . ^ $ * + ? ( ) [ ] { } |` preceded by `\`.
[[nodiscard]] std::string escape_instance_regex(std::string_view name);

/// One instance as the PDN writer sees it: its supply pins and the net each
/// pin maps to (every pin present).
struct PdnInstance {
  std::string name;
  SupplyPins pins;
  std::map<std::string, std::string, std::less<>> nets;
};

/// The entries `<regex> <vdd net> <gnd net> <vdd pin> <gnd pin>` in
/// instance-name byte order, then pair order; an instance with unequal
/// counts pairs the remaining pins with the last pin of the other kind and
/// adds warning DIGITAL-PLACE-031 to `warnings`. An instance with no power
/// or no ground pin writes nothing.
[[nodiscard]] std::vector<std::string> pdn_entries(std::vector<PdnInstance> instances,
                                                   std::vector<diag::Diagnostic>& warnings);

}  // namespace hefesto::digital::supply_detail

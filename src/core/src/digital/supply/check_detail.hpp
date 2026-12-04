// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The supply check of digital-flow-mixed-signal "Supply hookup" (design
// D7): from each supply pin's port geometry, placed in the parent, the
// parent paint connected to it (layout-connectivity "Connectivity within
// one cell") and the parent labels on that net. Reported:
//   - a pin no parent geometry touches (DIGITAL-PLACE-004);
//   - a pin whose net carries other names than its mapped net
//     (DIGITAL-PLACE-005);
//   - two pins with different mapped nets on one parent net
//     (DIGITAL-PLACE-006).
// Block interiors are not searched (block cells are read-only).
//
// Owner: PLACE (m10-digital-flow round 1, task 5.3).

#pragma once

#include <map>
#include <string>
#include <vector>

#include "digital/supply/pdn_detail.hpp"
#include "hefesto/db/geometry.hpp"

namespace hefesto::db {
class CellDef;
struct CellUse;
}  // namespace hefesto::db

namespace hefesto::tech {
class Technology;
}

namespace hefesto::digital::supply_detail {

/// One instance to check: its use in the parent, its supply pins and the
/// net each pin maps to.
struct InstanceSupply {
  const db::CellUse* use = nullptr;
  SupplyPins pins;
  std::map<std::string, std::string, std::less<>> nets;
};

enum class IssueKind : std::uint8_t { unconnected, wrong_net, short_circuit };

struct SupplyIssue {
  IssueKind kind = IssueKind::unconnected;
  std::string instance;
  std::string pin;
  std::string mapped;  // the pin's mapped net
  std::string found;   // wrong_net: the parent net found; short_circuit: "<instance>/<pin>" of the other pin
  db::Rect area;       // the pin's port geometry in parent coordinates

  friend bool operator==(const SupplyIssue&, const SupplyIssue&) = default;
};

/// The issues in instance order, then pin order (power, then ground); a
/// short is reported once, at the first pin of the pair.
[[nodiscard]] std::vector<SupplyIssue> check_supplies(const db::CellDef& parent, const tech::Technology& tech,
                                                      const std::vector<InstanceSupply>& instances,
                                                      bool magic_compat);

/// The diagnostic text of `issue`.
[[nodiscard]] std::string issue_text(const SupplyIssue& issue);

/// Its code (DIGITAL-PLACE-004, -005 or -006).
[[nodiscard]] std::string_view issue_code(IssueKind kind);

}  // namespace hefesto::digital::supply_detail

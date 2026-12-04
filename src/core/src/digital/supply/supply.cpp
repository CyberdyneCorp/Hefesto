// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the supply hookup (tasks.md 5.3-5.5 replace them).
//
// Owner: PLACE.

#include "hefesto/digital/supply/supply.hpp"

#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

SupplyMaps read_supply_maps(const db::CellDef& /*parent*/) {
  return {};
}

diag::Status write_supply_maps(editor::EditorState& /*editor*/, db::CellDef& /*parent*/, const SupplyMaps& /*maps*/) {
  return not_implemented("digital::write_supply_maps");
}

diag::Outcome<SupplyReport> supply_check(const editor::EditorState& /*editor*/, const db::CellDef& /*parent*/) {
  return not_implemented("digital::supply_check");
}

std::vector<std::string> pdn_macro_connections(const editor::EditorState& /*editor*/, const db::CellDef& /*parent*/) {
  return {};
}

std::string escape_instance_regex(std::string_view instance) {
  return std::string{instance};
}

diag::Status draw_strap(editor::EditorState& /*editor*/, const StrapRequest& /*request*/) {
  return not_implemented("digital::draw_strap");
}

}  // namespace hefesto::digital

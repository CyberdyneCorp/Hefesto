// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of placement and the halo (tasks.md 5.1, 5.2 replace them).
//
// Owner: PLACE.

#include "hefesto/digital/place/place.hpp"

#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

std::optional<DefOrientation> parse_def_orientation(std::string_view /*text*/) noexcept {
  return std::nullopt;
}

std::optional<DefOrientation> orientation_from_macros(std::string_view /*text*/) noexcept {
  return std::nullopt;
}

std::string_view orientation_name(DefOrientation /*o*/) noexcept {
  return "";
}

diag::Outcome<db::Transform> placement_transform(const db::Rect& /*bbox*/, const DecimalPoint& /*um*/,
                                                 DefOrientation /*orientation*/, const PlacementGrid& /*grid*/) {
  return not_implemented("digital::placement_transform");
}

std::string default_instance_name(const db::CellDef& /*parent*/, std::string_view /*block*/) {
  return {};
}

std::vector<Finding> halo_findings(const editor::EditorState& /*editor*/, const db::CellDef& /*parent*/) {
  return {};
}

}  // namespace hefesto::digital

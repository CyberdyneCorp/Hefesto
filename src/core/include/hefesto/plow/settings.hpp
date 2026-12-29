// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plowing settings of a session (capability plow, "plow command";
// openspec/changes/m12-plowing design D4): Magic's PlowJogHorizon,
// PlowDoStraighten and plowBoundaryList as values in the session
// (EditorState::plow) instead of globals, so two sessions plow
// independently.
//
// Owner: CMD (openspec/changes/m12-plowing design D3, D10).

#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "hefesto/db/geometry.hpp"

namespace hefesto::plow {

/// INFINITY of Magic (2^30 - 4): `plow nojogs` and any larger horizon
/// (Q-LEGACY-56).
inline constexpr std::int32_t kInfinity = (1 << 30) - 4;

/// The plow boundary (one at a time): the box in edit-cell coordinates and
/// in root coordinates, with the cells they belong to (by name).
struct PlowBoundary {
  std::string edit_def;
  db::Rect edit_area;
  std::string root_def;
  db::Rect root_area;

  friend bool operator==(const PlowBoundary&, const PlowBoundary&) = default;
};

struct PlowSettings {
  /// The jog horizon in internal units: 0 by default (jogs inserted
  /// freely), kInfinity with `plow nojogs`; a negative value is kept and
  /// acts as 0.
  std::int32_t jog_horizon = 0;
  /// `plow straighten`: run the straightening pass after each plow.
  bool straighten = false;
  std::optional<PlowBoundary> boundary;
  /// Q-LEGACY-62: the PLOW-TECH-002 note was printed in this session.
  bool empty_section_note_printed = false;

  friend bool operator==(const PlowSettings&, const PlowSettings&) = default;
};

}  // namespace hefesto::plow

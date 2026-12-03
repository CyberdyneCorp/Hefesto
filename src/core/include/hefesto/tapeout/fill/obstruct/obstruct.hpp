// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fill obstructions: blockage layers, the recognised seal ring, "no fill
// over" uses (HEFESTO_NOFILL, Q-TAPEOUT-49) and shuttle-reserved regions
// (capability tapeout-fill-and-density "Fill blockage and protected
// regions"; design D10 and "Area contracts" FILLCELL). Scaffold
// declarations; they answer CORE-NOTIMPL-011 (nofill_uses: none) until
// FILLCELL lands.
//
// Owner: FILLCELL.

#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/fill.hpp"

namespace hefesto::tapeout::fill {

/// The parent cell property listing the "no fill over" use ids.
inline constexpr std::string_view kNoFillProperty = "HEFESTO_NOFILL";

/// Obstructing rectangles in top-cell coordinates: for every layer (seal
/// ring, no-fill uses, reserved regions) and per fill layer.
struct Obstructions {
  std::vector<db::Rect> all_layers;
  std::vector<std::pair<std::string, std::vector<db::Rect>>> per_layer;  // fill layer name, rectangles
};

[[nodiscard]] diag::Outcome<Obstructions> collect_obstructions(const FillRequest& request);

/// The use ids of `parent`'s HEFESTO_NOFILL that name an existing use.
[[nodiscard]] std::vector<std::string> nofill_uses(const db::CellDef& parent);

/// Adds (`on`) or removes `use` from `parent`'s HEFESTO_NOFILL.
[[nodiscard]] diag::Status set_nofill(editor::EditorState& session, db::CellDef& parent, std::string_view use,
                                      bool on);

}  // namespace hefesto::tapeout::fill

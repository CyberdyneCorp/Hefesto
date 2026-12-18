// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fill obstructions: blockage layers, the recognised seal ring, "no fill
// over" uses (HEFESTO_NOFILL, Q-TAPEOUT-49) and shuttle-reserved regions
// (capability tapeout-fill-and-density "Fill blockage and protected
// regions"; design D10 and "Area contracts" FILLCELL). The no-fill list
// landed in round 2, collect_obstructions() in round 3.
//
// Owner: FILLCELL.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/api.hpp"

namespace hefesto::tapeout::fill {

/// The parent cell property listing the "no fill over" use ids.
inline constexpr std::string_view kNoFillProperty = "HEFESTO_NOFILL";

/// Obstructing rectangles in top-cell coordinates: per fill layer, and for
/// every layer (seal ring, no-fill uses, reserved regions).
struct Obstructions {
  std::vector<db::Rect> all_layers;
  std::vector<std::pair<std::string, std::vector<db::Rect>>> per_layer;  // fill layer name, rectangles
};

/// What obstructs every fill layer of `request`: each "no fill over" use's
/// bounding box, the recognised seal ring's band (outer less inner) and
/// `request.reserved`, in top-cell coordinates. `per_layer` stays empty:
/// the flows read their blockage layers themselves.
[[nodiscard]] diag::Outcome<Obstructions> collect_obstructions(const FillRequest& request);

/// The band of a seal ring: `outer` less `inner` as up to four rectangles.
[[nodiscard]] std::vector<db::Rect> ring_band(const db::Rect& outer, const db::Rect& inner);

/// The use ids of `parent`'s HEFESTO_NOFILL that name an existing use.
[[nodiscard]] std::vector<std::string> nofill_uses(const db::CellDef& parent);

/// Adds (`on`) or removes `use` from `parent`'s HEFESTO_NOFILL.
[[nodiscard]] diag::Status set_nofill(editor::EditorState& session, db::CellDef& parent, std::string_view use,
                                      bool on);

}  // namespace hefesto::tapeout::fill

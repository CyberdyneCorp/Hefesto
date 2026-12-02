// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The IHP sg13g2 seal ring generator (capability tapeout-seal-ring "IHP seal
// ring cells", "IHP seal ring assembly"; openspec/changes/
// m13-tapeout-sealring design.md D6, "Area contracts" IHP). Round 1 declares
// the contract; every function answers CORE-NOTIMPL-011 until IHP (tasks
// 6.1-6.4) lands it.
//
// Owner: IHP (contract by SCAFFOLD).

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::script {
class Interpreter;
}

namespace hefesto::tapeout::sealring::ihp {

using sky130::GenerationHost;
using sky130::PdkPaths;

/// One painted rectangle of a cell, in Magic internal units of ihp-sg13g2.
struct PaintedRect {
  std::string layer;
  db::Rect rect;
};

/// A native cell: name, rectangles in paint order, FIXED_BBOX.
struct CellSpec {
  std::string name;
  std::vector<PaintedRect> paint;
  db::Rect fixed_bbox;
};

/// `sealring_side<suffix>` of side length L (sealring_side.tcl).
[[nodiscard]] diag::Outcome<CellSpec> ihp_side_cell(db::Coord length, std::string_view suffix);
/// `sealring_corner` (sealring_corner.tcl, 219 rectangles).
[[nodiscard]] diag::Outcome<CellSpec> ihp_corner_cell();
/// True when the pinned PDK's two scripts have the checked SHA-256 digests.
[[nodiscard]] bool native_matches(const PdkPaths& pdk);
/// `sealring_complete` as generate_seal.py assembles it (Q-TAPEOUT-32..34).
[[nodiscard]] diag::Outcome<GeneratedRing> generate_ihp(const RingRequest& request, const PdkPaths& pdk,
                                                        GenerationHost& host, script::Interpreter* interpreter,
                                                        const CancelToken& cancel);

}  // namespace hefesto::tapeout::sealring::ihp

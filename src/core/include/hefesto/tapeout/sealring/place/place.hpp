// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Placement and recognition of seal rings (capability tapeout-seal-ring
// "sky130 seal ring placement", "Wrap chip for every recipe", "Seal ring
// recognition"; openspec/changes/m13-tapeout-sealring design.md D8, D11,
// "Area contracts" WRAP). Round 1 declares the contract: seal_into and
// wrap_chip answer CORE-NOTIMPL-011 and find_seal_ring finds nothing until
// WRAP (tasks 8.1, 8.2) lands them.
//
// Owner: WRAP (contract by SCAFFOLD).

#pragma once

#include <optional>
#include <string>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tech {
class Technology;
}

namespace hefesto::tapeout::sealring::place {

/// A recognised ring: the recipe, the ring instance (empty for gf180mcu
/// marker shapes) and its outer and inner rectangles in the top cell, in
/// internal units.
struct SealRingInfo {
  std::string recipe;
  std::string instance;
  db::Rect outer, inner;
};

struct WrapResult {
  std::string sealed_cell;  // <top>_sealed
  SealRingInfo ring;
};

/// Generates the ring and places it and `top` in a new cell, without the
/// editor's undo (the shuttle's SealRingPort adapter target, design D11).
[[nodiscard]] diag::Outcome<SealRingInfo> seal_into(db::CellDef& top, const Recipe& recipe,
                                                    const RingRequest& request, sky130::GenerationHost& host);
/// "Wrap chip" (Q-TAPEOUT-38): seal_into plus one undo group.
[[nodiscard]] diag::Outcome<WrapResult> wrap_chip(editor::EditorState& editor, const Recipe& recipe,
                                                  const RingRequest& request);
/// The seal ring of `top` (Q-TAPEOUT-42), if any.
[[nodiscard]] std::optional<SealRingInfo> find_seal_ring(const db::CellDef& top, const tech::Technology& technology);

}  // namespace hefesto::tapeout::sealring::place

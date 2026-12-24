// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Placement and recognition of seal rings (capability tapeout-seal-ring
// "sky130 seal ring placement", "Wrap chip for every recipe", "Seal ring
// recognition"; openspec/changes/m13-tapeout-sealring design.md D8, D11,
// "Area contracts" WRAP, amended in round 2: placement runs in a session,
// so seal_into and wrap_chip take the command context and the editor, and
// recognition reads the session's grid to give the inner rectangle).
//
// Owner: WRAP.

#pragma once

#include <optional>
#include <string_view>
#include <string>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::cmd {
class CommandContext;
}

namespace hefesto::db {
class CellDef;
}

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::sealring::place {

/// A recognised ring: the recipe, the ring instance and its outer and inner
/// rectangles in the top cell, in internal units.
struct SealRingInfo {
  std::string recipe;
  std::string instance;
  db::Rect outer, inner;
};

struct WrapResult {
  std::string sealed_cell;  // <top>_sealed
  SealRingInfo ring;
};

/// The drawn band of a recipe's ring in nm (the outer-to-inner distance):
/// sky130 6 µm, ihp-sg13g2 10.7 µm (2140 units), gf180mcu 16 µm (the pinned
/// reference's sealring_edge_width).
[[nodiscard]] db::Coord ring_band_nm(const Recipe& recipe) noexcept;

/// The band of a ring cell named `cell` of `recipe`, nullopt when the cell is not
/// one of the recipe's rings (ihp-sg13g2: `sealring`, the default PCell ring, and
/// `sealring_complete`, the `-magic` assembly).
[[nodiscard]] std::optional<db::Coord> ring_cell_band_nm(const Recipe& recipe, std::string_view cell);

/// Nanometres per internal unit of the session (its grid scale and the
/// technology's first cifoutput style; 10 nm per lambda without one).
[[nodiscard]] double nm_per_unit(const editor::EditorState& editor);

/// The chip area to seal: the edit cell's FIXED_BBOX if it has one, else
/// its bounding box, in internal units.
[[nodiscard]] db::Rect chip_boundary(const db::CellDef& top);

/// The offset of the chip inside the ring, in nm on both axes: sky130 6 µm,
/// ihp-sg13g2 the padframe corner (ihp::padframe_offset), gf180mcu the
/// recipe's ring width (or the program profile's).
[[nodiscard]] db::Coord inner_offset_nm(const Recipe& recipe, const RingRequest& request);

/// Generates the ring files of a validated request with the recipe's
/// generator (the session's technology gives the PDK paths).
[[nodiscard]] diag::Outcome<GeneratedRing> generate_ring(const Recipe& recipe, const RingRequest& request,
                                                         const editor::EditorState& editor,
                                                         sky130::GenerationHost& host, const CancelToken& cancel);

/// Generates the ring for the edit cell and places it and the edit cell in
/// a new cell `<top>_sealed` (ring at the origin, the chip's boundary at
/// the recipe's inner offset), which becomes the edit cell. The editor's
/// undo is not touched: the steps run with undo recording disabled (the
/// shuttle's SealRingPort adapter target, design D11, works on a scratch
/// session). TAPEOUT-SEALRING-021 when `<top>_sealed` exists without
/// `force`; the generator's own errors otherwise.
[[nodiscard]] diag::Outcome<WrapResult> seal_into(cmd::CommandContext& ctx, editor::EditorState& editor,
                                                  const Recipe& recipe, const RingRequest& request,
                                                  const CancelToken& cancel);

/// "Wrap chip" (Q-TAPEOUT-38): the same steps recorded as the running
/// command's one undo step. Files already written stay on undo.
[[nodiscard]] diag::Outcome<WrapResult> wrap_chip(cmd::CommandContext& ctx, editor::EditorState& editor,
                                                  const Recipe& recipe, const RingRequest& request,
                                                  const CancelToken& cancel);

/// The seal ring of `top` (Q-TAPEOUT-42): the first child instance (in the
/// cell's use order) of a cell named as one of the session technology's
/// recipes' top cells; outer = the child's FIXED_BBOX (else its bounding
/// box) in `top`, inner = outer less ring_band_nm on each side.
[[nodiscard]] std::optional<SealRingInfo> find_seal_ring(const editor::EditorState& editor, const db::CellDef& top);

}  // namespace hefesto::tapeout::sealring::place

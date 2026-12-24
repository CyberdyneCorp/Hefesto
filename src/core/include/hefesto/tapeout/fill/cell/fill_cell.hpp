// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The fill cell, regeneration, digest and status (capability
// tapeout-fill-and-density "Fill output and regeneration", "Fill
// staleness"; Q-TAPEOUT-48; design D10 and "Area contracts" FILLCELL).
// apply() and status() are declared in fill/api.hpp and defined here.
// status() and the digest landed in round 2 (tasks.md 7.2), apply() and
// clear_fill() in round 3 (tasks.md 7.1, cell/apply.cpp).
//
// Owner: FILLCELL.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "hefesto/db/cell.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::tapeout::fill {

/// The top cell property holding the drawn-geometry digest and recipe id.
inline constexpr std::string_view kFillDigestProperty = "HEFESTO_FILL_DIGEST";

/// SHA-256 of the drawn geometry reachable from the top cell (fill cells
/// and labels excluded).
using Digest = std::array<std::uint8_t, 32>;

/// The digest of `top` (Q-TAPEOUT-48): paint of the user planes as sorted
/// tiles per cell, uses as sorted (child digest, transform, array) records;
/// labels, use ids, the DRC and hint planes and the fill cell excluded.
[[nodiscard]] Digest fill_digest(const editor::EditorState& session, const db::CellDef& top);

/// True when `def` is the fill cell of `top`: `<top>_fill` or
/// `<top>_fill_pattern` (its tiles hang below it).
[[nodiscard]] bool is_fill_cell(const db::CellDef& top, const db::CellDef& def);

/// The layout fill generation reads: `top` itself when it instances no
/// fill cell, else a flat copy (in `library`) of its own paint and of every
/// other use, so a regeneration does not see the previous fill.
struct DrawnLayout {
  std::unique_ptr<db::CellLibrary> library;
  const db::CellDef* top = nullptr;
};
[[nodiscard]] diag::Outcome<DrawnLayout> drawn_layout(const tech::Technology& tech, const db::CellDef& top,
                                                      bool magic_compat);

/// `fillgen clear`: removes the fill use of `top`, deletes the fill cell and
/// its tiles and removes HEFESTO_FILL_DIGEST, as one undo step of the
/// running command. Nothing happens without a fill cell.
[[nodiscard]] diag::Status clear_fill(editor::EditorState& session, db::CellDef& top);

/// The HEFESTO_FILL_DIGEST value: `sha256:<64 hex> recipe:<id>`.
[[nodiscard]] std::string digest_property_value(const Digest& digest, std::string_view recipe_id);

}  // namespace hefesto::tapeout::fill

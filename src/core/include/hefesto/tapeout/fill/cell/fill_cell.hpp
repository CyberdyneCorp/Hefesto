// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The fill cell, regeneration, digest and status (capability
// tapeout-fill-and-density "Fill output and regeneration", "Fill
// staleness"; Q-TAPEOUT-48; design D10 and "Area contracts" FILLCELL).
// apply() and status() are declared in fill/fill.hpp and defined here.
// Scaffold definitions: apply() answers CORE-NOTIMPL-011, status() none and
// fill_digest() all zero, until FILLCELL lands.
//
// Owner: FILLCELL.

#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "hefesto/tapeout/fill/fill.hpp"

namespace hefesto::tapeout::fill {

/// The top cell property holding the drawn-geometry digest and recipe id.
inline constexpr std::string_view kFillDigestProperty = "HEFESTO_FILL_DIGEST";

/// SHA-256 of the drawn geometry reachable from the top cell (fill cells
/// and labels excluded).
using Digest = std::array<std::uint8_t, 32>;

[[nodiscard]] Digest fill_digest(const editor::EditorState& session, const db::CellDef& top);

}  // namespace hefesto::tapeout::fill

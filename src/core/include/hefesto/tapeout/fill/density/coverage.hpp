// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Window coverage for fill and density (capability tapeout-fill-and-density,
// requirement "Window coverage measurement"; openspec/changes/m13-tapeout-fill
// design D5, D9): D(L, W) on top of mask::coverage (`cif list cover`), with
// 64-bit area sums and Magic's single-precision result. The only
// magic-compat branch of the change is mask::coverage's Q-MASK-325 split-tile
// rule: a non-Manhattan tile counts as its full rectangle with magic-compat
// ON and as half of it with OFF.
// (Magic ref: cif/CIFsee.c:425-530)
//
// Owner: COVERAGE (openspec/changes/m13-tapeout-fill design D3).

#pragma once

#include <cstdint>
#include <memory>
#include <string_view>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/mask/gen/context.hpp"
#include "hefesto/mask/gen/generate.hpp"
#include "hefesto/mask/style/style.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::fill {

/// One coverage measurement: the covered area of the layer and the area of
/// the window, both in CIF units squared (64-bit sums).
struct CoverageArea {
  std::int64_t covered = 0;
  std::int64_t total = 0;

  /// Magic's `fcover`: (float)covered / (float)total, 0 when total is 0.
  [[nodiscard]] float value() const noexcept;
};

/// The generation source of `editor` with `magic_compat` in place of the
/// session's setting (the Q-MASK-325 branch follows it).
[[nodiscard]] mask::GenerationSource coverage_source(const editor::EditorState& editor, bool magic_compat);

/// The output style `name` of `editor` as `cif ostyle <name>` would load it
/// (exact name, else a unique prefix; rescaled to the session's lambda),
/// without changing the session's current style. MASK-STYLE-005/006 when
/// the name is ambiguous or unknown.
[[nodiscard]] diag::Outcome<std::shared_ptr<const mask::OutputStyle>> density_style(
    const editor::EditorState& editor, std::string_view name, bool magic_compat);

/// D(L, W) of `layer` of `style` over `area` of `cell` (flattened), with the
/// areas kept: mask::coverage under `source`.
[[nodiscard]] diag::Outcome<CoverageArea> measure_coverage(const mask::GenerationSource& source,
                                                           const mask::OutputStyle& style, const db::CellDef& cell,
                                                           std::string_view layer, const db::Rect& area,
                                                           mask::GenerationContext& ctx);

/// D(L, W) with the session's current output style (`cif list cover layer`
/// over `area`), the split-tile rule following `magic_compat`.
/// MASK-GEN-002 without a current style; MASK-GEN-001 for an unknown layer.
[[nodiscard]] diag::Outcome<float> coverage(const editor::EditorState& editor, const db::CellDef& cell,
                                            std::string_view layer, const db::Rect& area, bool magic_compat);

}  // namespace hefesto::tapeout::fill

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Window coverage for fill and density (openspec/changes/m13-tapeout-fill
// design D9): a thin layer over mask::coverage, which already sums in 64 bits
// and implements Q-MASK-325.
// Ported from Magic VLSI 8.3.694 (fc5daa9e) cif/CIFsee.c (CIFCoverageLayer);
// Magic is (c) the Regents of the University of California
// (THIRD_PARTY_NOTICES.md).
//
// Owner: COVERAGE.

#include "hefesto/tapeout/fill/density/coverage.hpp"

#include <cstdint>
#include <memory>
#include <string_view>

#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::tapeout::fill {

namespace {

constexpr std::string_view kNoStyle = "MASK-GEN-002";

}  // namespace

float CoverageArea::value() const noexcept {
  // CIFCoverageLayer: both operands are converted to float before dividing.
  return total > 0 ? static_cast<float>(covered) / static_cast<float>(total) : 0.0F;
}

mask::GenerationSource coverage_source(const editor::EditorState& editor, bool magic_compat) {
  mask::GenerationSource source = mask::generation_source(editor);
  source.compat.magic_compat = magic_compat;
  return source;
}

diag::Outcome<std::shared_ptr<const mask::OutputStyle>> density_style(const editor::EditorState& editor,
                                                                       std::string_view name, bool magic_compat) {
  // A copy of the set shares the styles, so selecting in it leaves the
  // session's current style alone.
  mask::OutputStyleSet set = editor.mask.output_styles;
  compat::CompatSettings compat;
  compat.magic_compat = magic_compat;
  diag::NullSink quiet;
  const diag::Status selected =
      mask::select_output_style(set, name, static_cast<std::int32_t>(editor.grid.lambda),
                                static_cast<std::int32_t>(editor.grid.internal), compat, quiet);
  if (!selected.ok()) {
    return selected.error();
  }
  return set.current_shared();
}

diag::Outcome<CoverageArea> measure_coverage(const mask::GenerationSource& source, const mask::OutputStyle& style,
                                             const db::CellDef& cell, std::string_view layer, const db::Rect& area,
                                             mask::GenerationContext& ctx) {
  diag::Outcome<mask::Coverage> c = mask::coverage(source, style, cell, layer, area, ctx);
  if (!c.ok()) {
    return c.error();
  }
  return CoverageArea{c.value().covered, c.value().total};
}

diag::Outcome<float> coverage(const editor::EditorState& editor, const db::CellDef& cell, std::string_view layer,
                              const db::Rect& area, bool magic_compat) {
  const mask::OutputStyle* style = editor.mask.output_styles.current_style();
  if (style == nullptr) {
    return diag::make(kNoStyle, "No CIF output style set!");
  }
  mask::GenerationContext ctx;
  diag::Outcome<CoverageArea> c = measure_coverage(coverage_source(editor, magic_compat), *style, cell, layer, area, ctx);
  if (!c.ok()) {
    return c.error();
  }
  return c.value().value();
}

}  // namespace hefesto::tapeout::fill

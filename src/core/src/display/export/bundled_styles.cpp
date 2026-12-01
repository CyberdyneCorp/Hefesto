// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The bundled 7bit display style set (capability plot-output "Platform
// mechanism of plot output", "SVG plot"; Q-MISC-44, Q-MISC-57): the
// embedded `mos.7bit.dstyle` and `mos.7bit.std.cmap`, read as Magic's null
// display reads them (GrLoadStyles, GrReadCMap). The last fallback of the
// `7bit` styles of `plot pnm` (plot/tech) and `plot svg`
// (null_display_styles).
//
// Owner: EXPORT (moved from plot/tech/pnm_files.cpp in M10 round 3).

#include "display/export/bundled_styles.hpp"

#include <utility>

#include "hefesto/diag/sink.hpp"
#include "hefesto/display/export/export.hpp"

namespace hefesto::display {

std::optional<StyleSet> bundled_7bit_style_set(const tech::Technology& tech, bool magic_compat) {
  if (tech.styles().style_family != "mos") {
    return std::nullopt;
  }
  const auto cmap_text = export_detail::bundled_display_file("mos.7bit.std.cmap");
  const auto dstyle_text = export_detail::bundled_display_file("mos.7bit.dstyle");
  if (!cmap_text || !dstyle_text) {
    return std::nullopt;
  }
  auto map = parse_color_map(*cmap_text, "mos.7bit.std.cmap", magic_compat);
  if (!map.ok()) {
    return std::nullopt;
  }
  StyleSet set;
  set.display_class = DisplayClass::bit7;
  set.colors = std::move(map).value();
  diag::NullSink quiet;
  auto table = parse_dstyle(*dstyle_text, "mos.7bit.dstyle", set.colors, magic_compat, quiet,
                            display_plane_mask(DisplayClass::bit7), 5);
  if (!table.ok()) {
    return std::nullopt;
  }
  set.table = std::move(table).value();
  set.types = resolve_type_styles(tech, set.table, quiet);
  return set;
}

}  // namespace hefesto::display

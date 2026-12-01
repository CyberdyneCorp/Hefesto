// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The bundled 7bit display style files (assets/display/: Magic's scmos
// mos.7bit.dstyle and mos.7bit.std.cmap, unmodified, embedded at build
// time; Q-MISC-44). display::bundled_7bit_style_set (export.hpp) reads them;
// plot/tech also finds them by name, as Magic finds them on its SysLibPath.
//
// Owner: EXPORT.

#pragma once

#include <optional>
#include <string_view>

namespace hefesto::display::export_detail {

/// The bundled copy of `name` (`mos.7bit.dstyle` or `mos.7bit.std.cmap`), or nullopt.
[[nodiscard]] std::optional<std::string_view> bundled_display_file(std::string_view name) noexcept;

}  // namespace hefesto::display::export_detail

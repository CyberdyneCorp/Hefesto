// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Number parsing and printing shared by the plot parameters, the `plot`
// command and the PostScript writer (private to plot/). Magic's StrIsInt
// and atoi, and its "%.3f" of a value promoted to double: printed with
// std::to_chars, correctly rounded like glibc's printf on every platform
// (plot-output "Plot output safety and limits", Q-MISC-54).
//
// Owner: PLOTCMD.

#pragma once

#include <string>
#include <string_view>

namespace hefesto::plot::detail {

/// Magic's StrIsInt: an optional sign followed by digits only; the empty
/// string and a lone sign pass, as in Magic (utils/strdup.c:125-134).
[[nodiscard]] bool magic_is_int(std::string_view text) noexcept;

/// Magic's atoi on an LP64 host ((int)strtol): leading blanks and a sign,
/// the longest digit prefix (saturated at the 64-bit limits), then the
/// low 32 bits, so the value is the same on every platform.
[[nodiscard]] int magic_atoi(std::string_view text) noexcept;

/// printf("%.3f", value).
[[nodiscard]] std::string fixed3(double value);

/// printf("%.3f", value) of a float, promoted to double as C's varargs do.
[[nodiscard]] inline std::string fixed3(float value) { return fixed3(static_cast<double>(value)); }

}  // namespace hefesto::plot::detail

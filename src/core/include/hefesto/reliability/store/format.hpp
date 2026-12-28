// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Locale-independent numbers of the reliability run files (capability
// reliability-ir-drop, "Reliability run storage"; design D8): C `%.6e` and
// `%.4f` through std::to_chars, and a classic-locale reader (std::from_chars
// for double needs macOS 26; the core targets macOS 14).
//
// Owner: IR (store).

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace hefesto::reliability {

/// C `%.6e`, e.g. `5.000000e-01`; `nan`, `inf` and `-inf` for non-finite
/// values.
[[nodiscard]] std::string format_e6(double value);
/// C `%.4f`, e.g. `1.2500`.
[[nodiscard]] std::string format_f4(double value);
/// A whole finite number in the C locale's grammar (strtod's, without
/// leading or trailing blanks); nullopt otherwise.
[[nodiscard]] std::optional<double> parse_double(std::string_view text);

}  // namespace hefesto::reliability

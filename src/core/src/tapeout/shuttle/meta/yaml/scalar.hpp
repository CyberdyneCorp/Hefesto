// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scalar decoding, YAML 1.1 resolution (as PyYAML's safe_load) and quoting
// for the info.yaml subset (openspec/changes/m13-tapeout-shuttle/design.md
// D6). Private to tapeout/shuttle/meta/yaml.
//
// Owner: META.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"

namespace hefesto::tapeout::shuttle::yaml::detail {

/// Decodes the inside of a double-quoted scalar (quotes removed). Escapes:
/// \0 \a \b \t \n \v \f \r \e \" \/ \\ \N \_ \L \P, space, \xXX, \uXXXX,
/// \UXXXXXXXX. False on an unknown or short escape.
[[nodiscard]] bool decode_double(std::string_view inner, std::string& out);

/// Decodes the inside of a single-quoted scalar ('' is one quote).
[[nodiscard]] std::string decode_single(std::string_view inner);

[[nodiscard]] bool resolves_null(std::string_view plain) noexcept;
[[nodiscard]] std::optional<bool> resolve_bool(std::string_view plain) noexcept;
[[nodiscard]] std::optional<std::int64_t> resolve_int(std::string_view plain) noexcept;

/// True when `text` can be written as a plain scalar (or key) and reads
/// back as the same string: no indicator at its start, no `: ` or ` #`,
/// no edge space, no control character, and no YAML 1.1 null, bool,
/// number, date or merge-key resolution.
[[nodiscard]] bool plain_safe(std::string_view text) noexcept;

/// `text` double-quoted with the escapes decode_double reads back.
[[nodiscard]] std::string double_quoted(std::string_view text);

/// The token for a stored value. A string keeps `original` when that style
/// can hold it (plain only when plain_safe, single-quoted without control
/// characters), else it is double-quoted; integers and booleans are plain.
[[nodiscard]] std::string format_value(const Scalar& value, ScalarStyle original);

/// A mapping key: plain when plain_safe, else double-quoted.
[[nodiscard]] std::string format_key(std::string_view key);

}  // namespace hefesto::tapeout::shuttle::yaml::detail

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to digital/install and digital/run: bounded JSON reading of
// untrusted run files (byte limit read first, nesting checked before
// parsing so nlohmann's recursion stays bounded, no exceptions) and the
// DIGITAL-RUN-018 diagnostic.
//
// Owner: RUN.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::run::detail {

using Json = nlohmann::json;

/// DIGITAL-RUN-018 naming the limit and the value.
[[nodiscard]] diag::Diagnostic limit_reached(std::string_view what, std::string_view limit, std::uint64_t value);

/// The deepest bracket nesting of JSON text, outside strings.
[[nodiscard]] std::size_t nesting_depth(std::string_view text) noexcept;

/// Parses `text` as JSON when its nesting is at most `max_depth`;
/// `code` + `what` name the failure.
[[nodiscard]] diag::Outcome<Json> parse_json(std::string_view text, std::size_t max_depth, std::string_view code,
                                             std::string_view what);

/// Reads and parses a JSON file under `max_bytes` (DIGITAL-RUN-018 above
/// it) and `max_depth`; a malformed file fails with `code`.
[[nodiscard]] diag::Outcome<Json> read_json_file(platform::FileSystem& fs, const platform::Path& path,
                                                 std::uint64_t max_bytes, std::size_t max_depth,
                                                 std::string_view code);

/// Two-space, sorted-key text with one trailing LF (nlohmann's json keeps
/// its members in a std::map, so keys are sorted).
[[nodiscard]] std::string pretty(const Json& value);

/// One-line text (settings values). Invalid UTF-8 is replaced, never thrown.
[[nodiscard]] std::string compact(const Json& value);

/// The string member `key` of `object`, or "" when absent or not a string.
[[nodiscard]] std::string string_member(const Json& object, std::string_view key);

}  // namespace hefesto::digital::run::detail

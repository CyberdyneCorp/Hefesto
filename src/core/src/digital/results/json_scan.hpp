// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to digital/results: a small JSON scanner that keeps the source
// text of each member value (metrics are shown with the precision found in
// the file, design D10), with a depth limit. It validates the grammar of
// what it scans (RFC 8259 values; strings decoded with their escapes).
//
// Owner: RESULTS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace hefesto::digital::results::detail {

enum class JsonKind : std::uint8_t { number, string, boolean, null, object, array };

struct RawMember {
  std::string key;
  JsonKind kind = JsonKind::null;
  std::string_view text;  // the value's source text (a string with its quotes)
  std::string string;     // the decoded value of a string
};

/// Scans the object starting at the first non-space byte of `text` (or at
/// `text` from `pos`), calling `member` for each member in file order;
/// `member` returns false to stop early (then scan_object returns true).
/// Returns false on a syntax error or when nesting exceeds `max_depth`;
/// `error` names the problem and `pos` is left near it.
bool scan_object(std::string_view text, std::size_t& pos, std::size_t max_depth,
                 const std::function<bool(RawMember&&)>& member, std::string& error);

/// The source text of the top-level member `key` of the object in `text`
/// (the first one), or an empty view when absent or malformed.
[[nodiscard]] std::string_view top_level_member(std::string_view text, std::string_view key, std::size_t max_depth);

/// Parses a JSON number text into a double (locale-independent); false when
/// it is not a number or not finite.
bool number_value(std::string_view text, double& out);

}  // namespace hefesto::digital::results::detail

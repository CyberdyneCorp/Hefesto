// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private helpers of the sign-off JSON readers (profile/, report/): reading
// a ByteSource under a byte cap, a nesting-depth pre-check so that a
// crafted document never drives the parser or the value's destructor into
// deep recursion (Q-TAPEOUT-63), and a type-checked `schema` test.
//
// Owner: MODEL.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/gds/stream/io.hpp"

namespace hefesto::tapeout::signoff::detail {

/// The deepest array/object nesting any sign-off JSON file may use.
inline constexpr std::size_t kMaxJsonDepth = 64;

/// True when `text` nests arrays and objects deeper than `max_depth`
/// (brackets inside strings are ignored).
[[nodiscard]] bool json_too_deep(std::string_view text, std::size_t max_depth = kMaxJsonDepth) noexcept;

/// True when `doc` is an object whose `schema` member is the unsigned
/// integer `version`. Any other type (array, string, bool, float, negative
/// or out-of-range number) is false, never a conversion or an exception.
[[nodiscard]] bool has_schema(const nlohmann::json& doc, std::uint64_t version) noexcept;

/// Reads `source` to its end; nullopt-like failure `over_cap` when it holds
/// more than `max_bytes` (never reads more than max_bytes + 1).
struct CappedRead {
  std::string bytes;
  bool over_cap = false;
};
[[nodiscard]] diag::Outcome<CappedRead> read_capped(gds::ByteSource& source, std::size_t max_bytes);

}  // namespace hefesto::tapeout::signoff::detail

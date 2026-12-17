// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to tapeout/fill/sky130: a minimal walk over the records of an
// in-memory GDS stream (big-endian 2-byte length, record type, data type,
// payload) for the tile-stream edits of the tiled fill (x/28 remap,
// obstructed elements, structure spans).
//
// Owner: SKYFILL.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace hefesto::tapeout::fill::sky130_detail {

namespace record {
inline constexpr unsigned char kUnits = 0x03;
inline constexpr unsigned char kStrName = 0x06;
inline constexpr unsigned char kEndStr = 0x07;
inline constexpr unsigned char kBoundary = 0x08;
inline constexpr unsigned char kPath = 0x09;
inline constexpr unsigned char kLayer = 0x0D;
inline constexpr unsigned char kDataType = 0x0E;
inline constexpr unsigned char kXy = 0x10;
inline constexpr unsigned char kEndEl = 0x11;
inline constexpr unsigned char kBox = 0x2D;
}  // namespace record

inline constexpr std::size_t kRecordHeader = 4;

[[nodiscard]] inline std::uint16_t get16(std::string_view s, std::size_t at) {
  return static_cast<std::uint16_t>((static_cast<unsigned>(static_cast<unsigned char>(s[at])) << 8U) |
                                    static_cast<unsigned char>(s[at + 1]));
}

inline void put16(std::string& s, std::size_t at, int value) {
  const auto v = static_cast<std::uint16_t>(value);
  s[at] = static_cast<char>(v >> 8U);
  s[at + 1] = static_cast<char>(v & 0xFFU);
}

/// Calls `visit(type, offset, length)` per record; stops at a short or
/// malformed record (a length below the header or past the end).
template <typename Visit>
void each_record(std::string_view s, Visit visit) {
  for (std::size_t at = 0; at + kRecordHeader <= s.size();) {
    const std::size_t length = get16(s, at);
    if (length < kRecordHeader || at + length > s.size()) {
      return;
    }
    visit(static_cast<unsigned char>(s[at + 2]), at, length);
    at += length;
  }
}

}  // namespace hefesto::tapeout::fill::sky130_detail

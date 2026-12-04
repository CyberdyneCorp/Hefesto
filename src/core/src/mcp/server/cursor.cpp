// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Pagination cursors and base64 (design D6).
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "hefesto/mcp/server/cursor.hpp"

#include <array>
#include <cstdint>

#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp {

namespace {

constexpr std::string_view kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int sextet(char c) noexcept {
  if (c >= 'A' && c <= 'Z') {
    return c - 'A';
  }
  if (c >= 'a' && c <= 'z') {
    return c - 'a' + 26;
  }
  if (c >= '0' && c <= '9') {
    return c - '0' + 52;
  }
  if (c == '+') {
    return 62;
  }
  return c == '/' ? 63 : -1;
}

diag::Diagnostic bad_cursor(std::string text) {
  return diag::make(codes::kInvalidParams, "Invalid cursor: " + std::move(text));
}

// Decodes one group of four characters (`pad` of them '=') into `out`;
// false when a character is not in the alphabet or the padding bits are
// not zero (non-canonical).
bool decode_group(std::string_view group, std::size_t pad, std::string& out) {
  std::uint32_t bits = 0;
  for (std::size_t k = 0; k < 4; ++k) {
    const int v = k < 4 - pad ? sextet(group[k]) : 0;
    if (v < 0) {
      return false;
    }
    bits = (bits << 6U) | static_cast<std::uint32_t>(v);
  }
  const std::array<char, 3> bytes = {static_cast<char>((bits >> 16U) & 0xFFU),
                                     static_cast<char>((bits >> 8U) & 0xFFU), static_cast<char>(bits & 0xFFU)};
  const std::size_t keep = 3 - pad;
  for (std::size_t k = keep; k < 3; ++k) {
    if (bytes.at(k) != 0) {
      return false;
    }
  }
  out.append(bytes.data(), keep);
  return true;
}

}  // namespace

std::string base64_encode(std::string_view bytes) {
  std::string out;
  out.reserve((bytes.size() + 2) / 3 * 4);
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    const std::size_t n = std::min<std::size_t>(3, bytes.size() - i);
    std::uint32_t bits = 0;
    for (std::size_t k = 0; k < 3; ++k) {
      bits = (bits << 8U) | (k < n ? static_cast<unsigned char>(bytes[i + k]) : 0U);
    }
    for (std::size_t k = 0; k < 4; ++k) {
      out += k <= n ? kAlphabet[(bits >> (18U - 6U * k)) & 0x3FU] : '=';
    }
  }
  return out;
}

std::optional<std::string> base64_decode(std::string_view text) {
  if (text.size() % 4 != 0) {
    return std::nullopt;
  }
  std::string out;
  out.reserve(text.size() / 4 * 3);
  for (std::size_t i = 0; i < text.size(); i += 4) {
    const std::string_view group = text.substr(i, 4);
    const bool last = i + 4 == text.size();
    const std::size_t pad = group.ends_with("==") ? 2 : group.ends_with('=') ? 1 : 0;
    if ((pad > 0 && !last) || !decode_group(group, pad, out)) {
      return std::nullopt;
    }
  }
  return out;
}

std::string Cursor::encode() const {
  std::string raw;
  raw += static_cast<char>(kVersion);
  raw += static_cast<char>(kind);
  raw += last_key;
  return base64_encode(raw);
}

diag::Outcome<Cursor> Cursor::decode(std::string_view text, CursorKind expected) {
  if (text.size() > (kMaxKey + 2 + 2) / 3 * 4) {
    return bad_cursor("too long");
  }
  const std::optional<std::string> raw = base64_decode(text);
  if (!raw || raw->size() < 2) {
    return bad_cursor("not a cursor of this server");
  }
  if (static_cast<std::uint8_t>((*raw)[0]) != kVersion) {
    return bad_cursor("unknown cursor version");
  }
  if (static_cast<CursorKind>(static_cast<std::uint8_t>((*raw)[1])) != expected) {
    return bad_cursor("the cursor belongs to another listing");
  }
  return Cursor{expected, raw->substr(2)};
}

}  // namespace hefesto::mcp

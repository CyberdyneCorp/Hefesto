// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: MODEL.

#include "tapeout/signoff/model/json_text.hpp"

#include <algorithm>
#include <array>
#include <span>

#include <nlohmann/json.hpp>

namespace hefesto::tapeout::signoff::detail {

bool json_too_deep(std::string_view text, std::size_t max_depth) noexcept {
  std::size_t depth = 0;
  bool in_string = false;
  bool escaped = false;
  for (const char c : text) {
    if (in_string) {
      escaped = !escaped && c == '\\';
      in_string = escaped || c != '"';
      continue;
    }
    if (c == '"') {
      in_string = true;
    } else if (c == '[' || c == '{') {
      if (++depth > max_depth) {
        return true;
      }
    } else if ((c == ']' || c == '}') && depth > 0) {
      --depth;
    }
  }
  return false;
}

bool has_schema(const nlohmann::json& doc, std::uint64_t version) noexcept {
  if (!doc.is_object()) {
    return false;
  }
  const auto it = doc.find("schema");
  return it != doc.end() && it->is_number_unsigned() && it->get<std::uint64_t>() == version;
}

diag::Outcome<CappedRead> read_capped(gds::ByteSource& source, std::size_t max_bytes) {
  CappedRead out;
  std::array<std::byte, 64 * 1024> chunk{};
  while (true) {
    // out.bytes.size() <= max_bytes here, so at least one byte is asked for.
    const std::size_t want = std::min(chunk.size(), max_bytes + 1 - out.bytes.size());
    auto got = source.read(std::span{chunk.data(), want});
    if (!got.ok()) {
      return got.error();
    }
    if (got.value() == 0) {
      return out;
    }
    out.bytes.append(reinterpret_cast<const char*>(chunk.data()), got.value());  // NOLINT(*-reinterpret-cast)
    if (out.bytes.size() > max_bytes) {
      out.over_cap = true;
      out.bytes.clear();
      return out;
    }
  }
}

}  // namespace hefesto::tapeout::signoff::detail

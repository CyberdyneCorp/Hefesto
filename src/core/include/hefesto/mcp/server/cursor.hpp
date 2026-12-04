// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Opaque pagination cursors (capability agent-mcp-server "MCP input
// limits" paging; design D6): base64 of a version byte, the listing kind and
// the last key of the page, validated on use. A cursor that does not decode,
// has another version or belongs to another listing fails with
// MCP-PROTO-004 (JSON-RPC -32602). Listings page in key order and continue
// after the key, so a cursor stays valid while items are added or removed.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::mcp {

/// The listings that page. Values are part of the cursor text: append only.
enum class CursorKind : std::uint8_t {
  tools = 1,       // tools/list
  resources = 2,   // resources/list
  templates = 3,   // resources/templates/list
  cells = 4,       // list_cells, hefesto://cells
  region = 5,      // query_region
  labels = 6,      // list_labels
  drc = 7,         // drc_check listings
  other = 8,       // any other tool listing
};

struct Cursor {
  static constexpr std::uint8_t kVersion = 1;
  /// The longest key a cursor carries (bytes).
  static constexpr std::size_t kMaxKey = 4096;

  CursorKind kind = CursorKind::tools;
  std::string last_key;  // the key of the last item of the previous page

  [[nodiscard]] std::string encode() const;
  /// Decodes `text` and checks that it belongs to `expected`.
  [[nodiscard]] static diag::Outcome<Cursor> decode(std::string_view text, CursorKind expected);

  friend bool operator==(const Cursor&, const Cursor&) = default;
};

/// RFC 4648 base64 with padding (also used for image content).
[[nodiscard]] std::string base64_encode(std::string_view bytes);
/// Strict decoding (canonical padding, no white space); nullopt on error.
[[nodiscard]] std::optional<std::string> base64_decode(std::string_view text);

}  // namespace hefesto::mcp

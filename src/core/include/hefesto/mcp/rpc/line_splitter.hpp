// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Framing of the MCP stdio transport (capability agent-mcp-server "Headless
// stdio server", "MCP input limits"; design D6): bytes are split at '\n',
// one '\r' before it is dropped, a line longer than the limit is discarded
// up to its newline without being buffered (one MCP-LIMIT-001 event), and a
// line that is not well-formed UTF-8 is reported (MCP-PROTO-001, JSON-RPC
// -32700). The buffer never holds more than the limit plus one fed chunk's
// worth of complete lines.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

namespace hefesto::mcp::rpc {

/// What the splitter yields for one line.
struct SplitEvent {
  enum class Kind : std::uint8_t {
    line,          // a complete line, `text` without '\n' and the '\r' before it
    too_long,      // a line over the limit, discarded (MCP-LIMIT-001)
    invalid_utf8,  // a line that is not well-formed UTF-8 (MCP-PROTO-001)
  };
  Kind kind = Kind::line;
  std::string text;  // only for `line`
};

/// True when `text` is well-formed UTF-8 (no overlong form, no surrogate,
/// nothing above U+10FFFF).
[[nodiscard]] bool is_valid_utf8(std::string_view text) noexcept;

/// The length of the well-formed UTF-8 sequence that starts at `text[at]`
/// (1 for ASCII), or 0 when the bytes there are not one.
[[nodiscard]] std::size_t utf8_sequence_length(std::string_view text, std::size_t at) noexcept;

class LineSplitter {
 public:
  explicit LineSplitter(std::size_t max_line = std::size_t{4} << 20U) : max_line_(max_line) {}

  /// Adds bytes read from the transport.
  void feed(std::string_view bytes);
  /// At end of input: an unterminated last line becomes a line event.
  void finish();
  /// The next event, oldest first; nullopt when none is complete.
  [[nodiscard]] std::optional<SplitEvent> next_line();

  /// Bytes held for the incomplete line (for tests of the bound).
  [[nodiscard]] std::size_t buffered() const noexcept { return partial_.size(); }

 private:
  void end_line();

  std::size_t max_line_;
  std::string partial_;
  bool discarding_ = false;
  std::deque<SplitEvent> ready_;
};

}  // namespace hefesto::mcp::rpc

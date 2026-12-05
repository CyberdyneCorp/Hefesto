// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The input and output limits of the MCP server (Q-AGENT-23, capability
// agent-mcp-server "MCP input limits"; time limits Q-AGENT-21). One struct
// so that a session can carry them in its configuration and tests can lower
// them; the defaults are the approved values.
//
// Owner: PROTO (m11-agent-mcp-server design D3, D6).

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace hefesto::mcp {

/// Limits of the JSON reader (design D4 `JsonLimits`), checked while parsing.
struct JsonLimits {
  std::size_t max_message = std::size_t{4} << 20U;  // bytes of one message (line)
  std::size_t max_depth = 64;                       // nesting of arrays and objects
  std::size_t max_string = std::size_t{1} << 20U;   // bytes of one string or key
  std::size_t max_array = 100'000;                  // elements of one array
  std::size_t max_members = 10'000;                 // members of one object
};

/// Every other limit of Q-AGENT-23 and the time limits of Q-AGENT-21.
struct Limits {
  JsonLimits json;
  std::size_t max_id_bytes = 256;                    // a string request id
  std::int64_t max_id_integer = (std::int64_t{1} << 53) - 1;  // |integer id|
  std::size_t max_pending_per_connection = 64;       // queued or running requests
  std::size_t max_calls_per_window = 100;            // tool calls per sliding window
  std::chrono::milliseconds rate_window{1000};
  std::size_t max_rectangles = 10'000;               // paint / erase
  std::size_t max_labels = 1'000;
  std::size_t default_page = 1'000;                  // items per listing page
  std::size_t max_page = 10'000;                     // `limit` at most
  std::size_t max_result_text = std::size_t{8} << 20U;  // bytes of one result's text
  std::size_t max_inline_netlist = std::size_t{1} << 20U;
  std::size_t max_image_side = 4'096;                // pixels
  std::size_t max_image_bytes = std::size_t{16} << 20U;  // PNG bytes
  std::uint64_t audit_rotation_bytes = std::uint64_t{64} << 20U;
  std::size_t max_connections = 4;                   // desktop
  std::chrono::seconds read_edit_timeout{30};
  std::chrono::seconds run_timeout{600};
  std::chrono::milliseconds progress_interval{250};
};

}  // namespace hefesto::mcp

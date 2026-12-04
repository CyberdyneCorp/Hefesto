// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A tool's descriptor (capability agent-mcp-server "Tool registry shared
// with the layout agent"; design D4, D8): name, title, description, class,
// the input and output JSON Schemas (the D8 subset, checked by the
// registry's self-check), the annotations and the commands the tool runs,
// which decide whether it is listed in a session (Q-AGENT-13).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#pragma once

#include <string>
#include <vector>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/mcp/tools/grant.hpp"

namespace hefesto::mcp::tools {

/// MCP tool annotations. `readOnlyHint` follows the class (true for
/// `read`); `openWorldHint` is always false.
struct Annotations {
  bool destructive = false;  // deletes or overwrites (destructiveHint)
  bool idempotent = false;   // idempotentHint
};

struct ToolDescriptor {
  std::string name;   // [a-z][a-z0-9_]*, at most 64 bytes
  std::string title;
  std::string description;
  ToolClass cls = ToolClass::read;
  Json input_schema;   // an object schema; `timeout_s` is added by the registry
  Json output_schema;  // an object schema; `diagnostics` is added by the registry
  Annotations annotations;
  /// The command words the tool runs (the first word of each command, e.g.
  /// "box", "paint", "block"): the tool is listed and callable only when
  /// every one is registered in the session's command registry.
  std::vector<std::string> commands;
};

}  // namespace hefesto::mcp::tools

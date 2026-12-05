// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Registration of Hefesto's built-in tools (capability agent-mcp-server
// "Tool catalogue"; design D9). Declared by the TOOLS root; defined in
// src/core/src/mcp/tools/builtin.cpp by the READ, EDIT and RUN workstreams,
// which calls one register_*_tools(Registry&) per tools/ subdirectory.
//
// Owner: TOOLS root (declaration); READ/EDIT/RUN (definition).

#pragma once

#include "hefesto/mcp/tools/registry.hpp"

namespace hefesto::mcp::tools {

/// Adds every built-in tool to `registry`.
void register_builtin_tools(Registry& registry);

}  // namespace hefesto::mcp::tools

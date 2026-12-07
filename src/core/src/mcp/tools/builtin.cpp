// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// register_builtin_tools: the tool catalogue of round 1, one registration
// function per class directory (design "Area contracts").
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/builtin.hpp"

#include "hefesto/mcp/tools/edit/edit_tools.hpp"
#include "hefesto/mcp/tools/image/image_tools.hpp"
#include "hefesto/mcp/tools/read/read_tools.hpp"
#include "hefesto/mcp/tools/run/run_tools.hpp"

namespace hefesto::mcp::tools {

void register_builtin_tools(Registry& registry) {
  read::register_read_tools(registry);
  edit::register_edit_tools(registry);
  run::register_run_tools(registry);
  image::register_image_tools(registry);
}

}  // namespace hefesto::mcp::tools

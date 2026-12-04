// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// EmptyResourceProvider (tests, and sessions before RES lands).
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "hefesto/mcp/server/resource_provider.hpp"

#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp {

diag::Outcome<std::vector<ResourceContents>> EmptyResourceProvider::read(std::string_view uri) {
  return diag::make(codes::kUnknownResource, "Unknown resource: " + std::string{uri});
}

}  // namespace hefesto::mcp

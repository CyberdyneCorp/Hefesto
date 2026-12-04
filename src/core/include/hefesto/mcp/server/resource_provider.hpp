// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The resources interface the server dispatches resources/list,
// resources/read and resources/templates/list to (capability
// agent-mcp-server "Resources"; design D11, Q-AGENT-25). RES's Catalogue
// implements it; the server only pages, encodes cursors and maps errors:
// a read whose diagnostic is MCP-RES-001 answers -32002 with `data.uri`.
// Calls run on the session's call queue, one at a time with tool calls.
//
// Owner: PROTO (m11-agent-mcp-server design D3, D4 as landed).

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/mcp/server/cursor.hpp"

namespace hefesto::mcp {

struct Resource {
  std::string uri;
  std::string name;
  std::string title;
  std::string description;
  std::string mime_type = "application/json";
};

struct ResourcePage {
  std::vector<Resource> resources;
  /// The key of the last item when more follow (the server encodes it as
  /// a CursorKind::resources cursor), nullopt on the last page.
  std::optional<std::string> next_after;
};

struct ResourceTemplate {
  std::string uri_template;  // e.g. "hefesto://cell/{name}"
  std::string name;
  std::string title;
  std::string description;
  std::string mime_type = "application/json";
};

/// One `contents` entry of resources/read (text resources only).
struct ResourceContents {
  std::string uri;
  std::string mime_type = "application/json";
  std::string text;
};

class ResourceProvider {
 public:
  ResourceProvider() = default;
  ResourceProvider(const ResourceProvider&) = delete;
  ResourceProvider& operator=(const ResourceProvider&) = delete;
  virtual ~ResourceProvider() = default;

  /// Up to `limit` resources whose key sorts after `after` (all from the
  /// start when nullopt), in key order.
  [[nodiscard]] virtual diag::Outcome<ResourcePage> list(const std::optional<std::string>& after,
                                                         std::size_t limit) = 0;
  /// The contents of `uri`; MCP-RES-001 for an unknown URI or cell.
  [[nodiscard]] virtual diag::Outcome<std::vector<ResourceContents>> read(std::string_view uri) = 0;
  /// Every template, in a fixed order.
  [[nodiscard]] virtual std::vector<ResourceTemplate> templates() = 0;
};

/// A provider with no resources (tests, and sessions before RES lands).
class EmptyResourceProvider final : public ResourceProvider {
 public:
  [[nodiscard]] diag::Outcome<ResourcePage> list(const std::optional<std::string>&, std::size_t) override {
    return ResourcePage{};
  }
  [[nodiscard]] diag::Outcome<std::vector<ResourceContents>> read(std::string_view uri) override;
  [[nodiscard]] std::vector<ResourceTemplate> templates() override { return {}; }
};

}  // namespace hefesto::mcp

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
// Subscriptions (task 8.4; "Subscribed cell changes", "Cell list changes"):
// a provider reports changes of the session to its listeners (one per
// connection, the server's Subscriptions) after every command, on the
// thread that ran it: the cells whose contents changed, as canonical
// `hefesto://cell/<name>` URIs, and whether the list of cells changed
// (a cell created or deleted). At the end of a coalescing window the
// server asks refresh(), on the session's call queue, for the subscribed
// URIs whose contents differ from the fingerprints it kept and for cell
// renames, which no per-command check sees.
//
// Owner: PROTO (m11-agent-mcp-server design D3, D4 as landed).

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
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

/// Receives a provider's change reports (see above). Called on the session's
/// command thread, possibly while it holds the database lock: a listener
/// only records what it is told and returns.
class ResourceListener {
 public:
  ResourceListener() = default;
  ResourceListener(const ResourceListener&) = delete;
  ResourceListener& operator=(const ResourceListener&) = delete;
  virtual ~ResourceListener() = default;

  /// After every command: the canonical URIs whose contents it changed
  /// (empty when none) and whether it created or deleted a cell.
  virtual void resources_changed(const std::vector<std::string>& uris, bool list_changed) = 0;
};

/// What one listener's refresh() compares against: the content fingerprint
/// of each subscribed URI (canonical form) as last reported.
struct RefreshState {
  std::map<std::string, std::uint64_t, std::less<>> fingerprints;
};

struct RefreshResult {
  std::vector<std::string> changed;  // canonical URIs among the subscribed ones
  bool list_changed = false;         // a cell was renamed since the last refresh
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

  /// resources/subscribe of `uri`: its canonical form, with its current
  /// fingerprint stored in `state`. MCP-RES-001 for an unknown resource,
  /// MCP-RES-002 for one that cannot be subscribed to. The default
  /// subscribes nothing (MCP-RES-002).
  [[nodiscard]] virtual diag::Outcome<std::string> subscribe(std::string_view uri, RefreshState& state);
  /// The canonical form of `uri` (the key subscriptions are kept under);
  /// the default is `uri` itself.
  [[nodiscard]] virtual std::string canonical_uri(std::string_view uri) { return std::string{uri}; }
  /// Listeners are not owned; each is removed before it is destroyed.
  virtual void add_listener(ResourceListener& listener) { (void)listener; }
  virtual void remove_listener(ResourceListener& listener) { (void)listener; }
  /// The end of a coalescing window of `self` (called on the session's call
  /// queue): which of the URIs in `state` changed since their fingerprints
  /// (updated), and whether a cell was renamed, which is also reported to
  /// every other listener as a list change.
  [[nodiscard]] virtual RefreshResult refresh(RefreshState& state, ResourceListener* self) {
    (void)state;
    (void)self;
    return {};
  }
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

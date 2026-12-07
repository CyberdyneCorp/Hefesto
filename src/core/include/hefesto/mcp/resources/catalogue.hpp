// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `hefesto://` resources (capability agent-mcp-server "Resources";
// Q-AGENT-25; design D11): the ResourceProvider the server dispatches
// resources/list, resources/read and resources/templates/list to.
//
//   hefesto://session      project, technology, edit cell, units, granted
//                          classes and limits
//   hefesto://tech         technology summary
//   hefesto://tech/layers  layers with aliases, plane, contact flag
//   hefesto://tech/rules   the compiled rule table (Q-AGENT-2)
//   hefesto://cells        the cell list (paged by the reader with `cursor`
//                          and `limit` query parameters)
//   templates:
//   hefesto://cell/{name}         cell information
//   hefesto://drc/{cell}          the cell's DRC error tiles as last checked
//   hefesto://lvs/{cell}          the last LVS result the `lvs` tool recorded
//                                 (ResultStore; `result` null before)
//   hefesto://diagnostics/{code}  the code's summary (text/plain)
//
// Reads use the read tools' functions (no second implementation). An
// unknown URI or cell is MCP-RES-001 (-32002 with data.uri).
//
// Subscriptions (task 8.4, design D11): the catalogue's ChangeTracker
// reports the cells each command changed and cell creations and deletions
// to the connections' listeners; refresh() compares the content
// fingerprints of a connection's subscribed URIs (FNV-1a of the text
// resources/read returns) and the cell names (renames, Q-AGENT-59) under
// the database's shared lock. Every resource above and every template
// instance of an existing cell can be subscribed, except
// hefesto://diagnostics/{code} (fixed text) and a URI with query
// parameters (a page of hefesto://cells): MCP-RES-002. Build and destroy
// the catalogue on the session's command thread, or while no command runs.
//
// Owner: TOOLS round 1, RES (openspec/changes/m11-agent-mcp-server design D3).

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/mcp/resources/results.hpp"
#include "hefesto/mcp/server/resource_provider.hpp"
#include "hefesto/mcp/tools/grant.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::mcp::resources {

class ChangeTracker;

/// What hefesto://session reports beyond the editor state.
struct SessionInfo {
  std::string project;  // the project folder
  tools::Grant grant;
};

/// The URI of one hefesto resource, split: `hefesto://cell/inv?limit=5` ->
/// path "cell/inv", query {limit: 5}. Percent-escapes in the path are
/// decoded; nullopt for another scheme, a malformed escape or a path that
/// is too long (4 KiB).
struct ParsedUri {
  std::string path;
  std::optional<std::string> cursor;
  std::optional<std::size_t> limit;
};
[[nodiscard]] std::optional<ParsedUri> parse_uri(std::string_view uri);

class Catalogue final : public ResourceProvider {
 public:
  Catalogue(editor::EditorState& editor, SessionInfo info);
  ~Catalogue() override;
  Catalogue(const Catalogue&) = delete;
  Catalogue& operator=(const Catalogue&) = delete;

  [[nodiscard]] diag::Outcome<ResourcePage> list(const std::optional<std::string>& after, std::size_t limit) override;
  [[nodiscard]] diag::Outcome<std::vector<ResourceContents>> read(std::string_view uri) override;
  [[nodiscard]] std::vector<ResourceTemplate> templates() override;

  [[nodiscard]] diag::Outcome<std::string> subscribe(std::string_view uri, RefreshState& state) override;
  [[nodiscard]] std::string canonical_uri(std::string_view uri) override;
  void add_listener(ResourceListener& listener) override;
  void remove_listener(ResourceListener& listener) override;
  [[nodiscard]] RefreshResult refresh(RefreshState& state, ResourceListener* self) override;

  /// The session's run results (hefesto://lvs/{cell}).
  [[nodiscard]] ResultStore& results() noexcept { return results_; }

  /// Updates the granted classes reported by hefesto://session.
  void set_grant(tools::Grant grant) { info_.grant = std::move(grant); }

 private:
  [[nodiscard]] diag::Outcome<std::vector<ResourceContents>> read_cells(std::string_view uri,
                                                                        const ParsedUri& parsed);
  [[nodiscard]] diag::Outcome<std::vector<ResourceContents>> read_template(std::string_view uri,
                                                                           const std::string& path);

  /// FNV-1a of the text resources/read gives for `uri`; nullopt when it
  /// cannot be read (a deleted cell).
  [[nodiscard]] std::optional<std::uint64_t> fingerprint(std::string_view uri);

  editor::EditorState& editor_;
  SessionInfo info_;
  ResultStore results_;
  std::unique_ptr<ChangeTracker> tracker_;
};


}  // namespace hefesto::mcp::resources

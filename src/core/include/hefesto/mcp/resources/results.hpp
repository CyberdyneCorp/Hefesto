// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run results the `hefesto://` resources show (capability
// agent-mcp-server "Resources": `hefesto://lvs/{cell}`, the last LVS
// result summary; task 13.1). One store per session, owned by the
// session's resources::Catalogue and found through the editor, so the
// `lvs` tool records into it without knowing the catalogue. A session
// without a catalogue (tests of a tool alone) has no store: the tool then
// records nothing.
//
// Owner: RES (m11-agent-mcp-server round 2, workstream RUN-RES).

#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/mcp/json/json.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::mcp::resources {

class ResultStore {
 public:
  ResultStore() = default;
  ResultStore(const ResultStore&) = delete;
  ResultStore& operator=(const ResultStore&) = delete;

  /// Records `summary` as the last LVS result of `cell`.
  void record_lvs(const std::string& cell, Json summary);
  /// The last LVS result of `cell`, nullopt when none was recorded.
  [[nodiscard]] std::optional<Json> lvs(std::string_view cell) const;

  /// The store registered for `editor`, or nullptr.
  [[nodiscard]] static ResultStore* of(const editor::EditorState& editor);
  /// Registers `store` for `editor` (nullptr: unregisters it). The
  /// catalogue registers its store when built and unregisters it when
  /// destroyed.
  static void attach(const editor::EditorState& editor, ResultStore* store);

 private:
  mutable std::mutex mutex_;
  std::map<std::string, Json, std::less<>> lvs_;
};

}  // namespace hefesto::mcp::resources

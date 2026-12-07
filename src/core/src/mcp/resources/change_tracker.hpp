// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: the change source of the `hefesto://` resources (design D11,
// task 8.4). A ChangeTracker sits in front of the session's change
// recorder (the undo recorder): every database change reaches it first,
// it notes the cell and passes the change on unchanged. A post-command
// update handler (ui::UiState::update_handlers, run by
// editor::post_command after every command) then reports the cells the
// command changed, as `hefesto://cell/<name>` URIs, and whether the number
// of cells changed (a cell created or deleted) to every listener. Renames
// change neither: names_changed() compares a fingerprint of the cell names
// when a listener's coalescing window ends.
//
// Construct and destroy it on the session's command thread, or while no
// command runs. One tracker per editor at a time: it restores the recorder
// it replaced when it is destroyed.
//
// Owner: RES (m11-agent-mcp-server round 2, workstream RUN-RES).

#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/change_recorder.hpp"
#include "hefesto/mcp/server/resource_provider.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::mcp::resources {

class ChangeTracker final : public db::ChangeRecorder {
 public:
  explicit ChangeTracker(editor::EditorState& editor);
  ~ChangeTracker() override;
  ChangeTracker(const ChangeTracker&) = delete;
  ChangeTracker& operator=(const ChangeTracker&) = delete;

  void add_listener(ResourceListener& listener);
  void remove_listener(ResourceListener& listener);

  /// The post-command report (the update handler calls it).
  void after_command();
  /// True when the cell names differ from the last call (or construction);
  /// the session's thread.
  [[nodiscard]] bool names_changed();
  /// Reports a list change to every listener but `except`.
  void broadcast_list_changed(const ResourceListener* except);

  // db::ChangeRecorder: note the cell, then forward to the replaced recorder.
  void tile_changed(db::CellDef& def, const db::TileChange& change) override;
  void split_changed(db::CellDef& def, const db::SplitChange& change) override;
  void label_put(db::CellDef& def, const db::Label& label) override;
  void label_erased(db::CellDef& def, const db::Label& label) override;
  void use_placed(db::CellDef& parent, const db::CellUse& use) override;
  void use_deleted(db::CellDef& parent, const db::CellUse& use) override;
  void use_id_cleared(db::CellDef& parent, const db::CellUse& use, std::string_view old_id) override;
  void use_id_set(db::CellDef& parent, const db::CellUse& use, std::string_view new_id) override;
  void use_locked(db::CellDef& parent, const db::CellUse& use, bool locked) override;
  void modified_changed(db::CellDef& def, bool was_modified) override;
  void property_changed(db::CellDef& def, std::string_view name, const std::optional<db::PropertyValue>& old_value,
                        const std::optional<db::PropertyValue>& new_value) override;
  void cell_removed(db::CellDef& def) override;

 private:
  void note(const db::CellDef& def);
  [[nodiscard]] std::uint64_t names_fingerprint() const;

  editor::EditorState& editor_;
  db::ChangeRecorder* next_;  // the recorder this one replaced (may be null)
  std::mutex mutex_;          // guards everything below
  std::set<std::string, std::less<>> touched_;
  const db::CellDef* last_ = nullptr;  // the last cell noted (skips repeats)
  bool removed_ = false;
  std::vector<ResourceListener*> listeners_;
  std::size_t last_size_ = 0;
  std::uint64_t names_ = 0;
};

}  // namespace hefesto::mcp::resources

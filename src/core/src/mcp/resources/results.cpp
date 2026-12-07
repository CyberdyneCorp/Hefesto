// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run results the `hefesto://` resources show (see results.hpp).
//
// Owner: RES (m11-agent-mcp-server round 2, workstream RUN-RES).

#include "hefesto/mcp/resources/results.hpp"

#include <utility>

namespace hefesto::mcp::resources {

namespace {

struct Registry {
  std::mutex mutex;
  std::map<const editor::EditorState*, ResultStore*> stores;
};

Registry& registry() {
  static Registry instance;
  return instance;
}

}  // namespace

void ResultStore::record_lvs(const std::string& cell, Json summary) {
  const std::lock_guard lock{mutex_};
  lvs_[cell] = std::move(summary);
}

std::optional<Json> ResultStore::lvs(std::string_view cell) const {
  const std::lock_guard lock{mutex_};
  if (const auto it = lvs_.find(cell); it != lvs_.end()) {
    return it->second;
  }
  return std::nullopt;
}

ResultStore* ResultStore::of(const editor::EditorState& editor) {
  Registry& r = registry();
  const std::lock_guard lock{r.mutex};
  const auto it = r.stores.find(&editor);
  return it == r.stores.end() ? nullptr : it->second;
}

void ResultStore::attach(const editor::EditorState& editor, ResultStore* store) {
  Registry& r = registry();
  const std::lock_guard lock{r.mutex};
  if (store == nullptr) {
    r.stores.erase(&editor);
  } else {
    r.stores[&editor] = store;
  }
}

}  // namespace hefesto::mcp::resources

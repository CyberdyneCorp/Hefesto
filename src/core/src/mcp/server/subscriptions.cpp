// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The resource subscriptions of one connection (see subscriptions.hpp).
//
// Owner: RES (m11-agent-mcp-server round 2, workstream RUN-RES).

#include "hefesto/mcp/server/subscriptions.hpp"

#include <utility>

#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp {

Subscriptions::Subscriptions(Clock& clock, std::chrono::milliseconds window, std::size_t max)
    : clock_(clock), window_(window), max_(max) {}

diag::Status Subscriptions::add(const std::string& canonical, const std::string& uri) {
  const std::lock_guard lock{mutex_};
  if (subscribed_.contains(canonical)) {
    return diag::Done{};
  }
  if (subscribed_.size() >= max_) {
    return diag::make(codes::kNotSubscribable, "The connection already holds " + std::to_string(max_) +
                                                   " subscriptions; unsubscribe one first.");
  }
  subscribed_.emplace(canonical, uri);
  return diag::Done{};
}

void Subscriptions::remove(const std::string& canonical) {
  const std::lock_guard lock{mutex_};
  subscribed_.erase(canonical);
  changed_.erase(canonical);
  state_.fingerprints.erase(canonical);
}

std::size_t Subscriptions::size() const {
  const std::lock_guard lock{mutex_};
  return subscribed_.size();
}

void Subscriptions::open_window_locked() {
  if (!opened_) {
    opened_ = clock_.now();
  }
}

void Subscriptions::resources_changed(const std::vector<std::string>& uris, bool list_changed) {
  const std::lock_guard lock{mutex_};
  // Every command opens a window, also one that changed nothing the
  // listener sees: refresh() then looks for what no per-command check
  // finds (renames, DRC and LVS results, the session's edit cell).
  open_window_locked();
  for (const std::string& uri : uris) {
    if (subscribed_.contains(uri)) {
      changed_.insert(uri);
    }
  }
  list_changed_ = list_changed_ || list_changed;
}

bool Subscriptions::due() const {
  const std::lock_guard lock{mutex_};
  return opened_ && clock_.now() - *opened_ >= window_;
}

Subscriptions::Batch Subscriptions::take(const std::vector<std::string>& also, bool list_also) {
  const std::lock_guard lock{mutex_};
  for (const std::string& uri : also) {
    if (subscribed_.contains(uri)) {
      changed_.insert(uri);
    }
  }
  Batch batch;
  for (const std::string& canonical : changed_) {
    if (const auto it = subscribed_.find(canonical); it != subscribed_.end()) {
      batch.updated.push_back(it->second);
    }
  }
  batch.list_changed = list_changed_ || list_also;
  changed_.clear();
  list_changed_ = false;
  opened_.reset();
  return batch;
}

}  // namespace hefesto::mcp

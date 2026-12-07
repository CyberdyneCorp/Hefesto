// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The change source of the `hefesto://` resources (see change_tracker.hpp).
//
// Owner: RES (m11-agent-mcp-server round 2, workstream RUN-RES).

#include "mcp/resources/change_tracker.hpp"

#include <algorithm>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/ui/state.hpp"

namespace hefesto::mcp::resources {

namespace {

constexpr std::string_view kCellPrefix = "hefesto://cell/";

/// The update handler: a type of its own, so the destructor finds it again.
struct TrackerHook {
  ChangeTracker* tracker = nullptr;
  void operator()(editor::EditorState& /*editor*/) const { tracker->after_command(); }
};

std::uint64_t fnv1a(std::string_view text) {
  std::uint64_t h = 1469598103934665603ULL;
  for (const char c : text) {
    h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
  }
  return h;
}

}  // namespace

ChangeTracker::ChangeTracker(editor::EditorState& editor) : editor_(editor), next_(editor.cells.recorder()) {
  last_size_ = editor_.cells.size();
  names_ = names_fingerprint();
  editor_.cells.set_recorder(this);
  ui::state(editor_).update_handlers.emplace_back(TrackerHook{this});
}

ChangeTracker::~ChangeTracker() {
  if (editor_.cells.recorder() == this) {
    editor_.cells.set_recorder(next_);
  }
  auto& handlers = ui::state(editor_).update_handlers;
  std::erase_if(handlers, [this](const auto& handler) {
    const auto* hook = handler.template target<TrackerHook>();
    return hook != nullptr && hook->tracker == this;
  });
}

void ChangeTracker::add_listener(ResourceListener& listener) {
  const std::lock_guard lock{mutex_};
  if (std::ranges::find(listeners_, &listener) == listeners_.end()) {
    listeners_.push_back(&listener);
  }
}

void ChangeTracker::remove_listener(ResourceListener& listener) {
  const std::lock_guard lock{mutex_};
  std::erase(listeners_, &listener);
}

void ChangeTracker::note(const db::CellDef& def) {
  const std::lock_guard lock{mutex_};
  if (&def == last_) {
    return;
  }
  last_ = &def;
  touched_.insert(def.name());
}

void ChangeTracker::after_command() {
  const std::lock_guard lock{mutex_};
  const std::size_t size = editor_.cells.size();
  const bool list_changed = removed_ || size != last_size_;
  last_size_ = size;
  removed_ = false;
  last_ = nullptr;
  std::vector<std::string> uris;
  uris.reserve(touched_.size());
  for (const std::string& name : touched_) {
    uris.push_back(std::string{kCellPrefix} + name);
  }
  touched_.clear();
  for (ResourceListener* listener : listeners_) {
    listener->resources_changed(uris, list_changed);
  }
}

std::uint64_t ChangeTracker::names_fingerprint() const {
  // Order-independent: the library's iteration order may change on a rename.
  std::uint64_t sum = 0;
  std::uint64_t count = 0;
  editor_.cells.for_each([&](db::CellDef& def) {
    if (!def.flags().internal) {
      sum += fnv1a(def.name());
      ++count;
    }
  });
  return sum ^ (count * 0x9E3779B97F4A7C15ULL);
}

bool ChangeTracker::names_changed() {
  const std::uint64_t now = names_fingerprint();
  const std::lock_guard lock{mutex_};
  const bool changed = now != names_;
  names_ = now;
  return changed;
}

void ChangeTracker::broadcast_list_changed(const ResourceListener* except) {
  const std::lock_guard lock{mutex_};
  for (ResourceListener* listener : listeners_) {
    if (listener != except) {
      listener->resources_changed({}, true);
    }
  }
}

void ChangeTracker::tile_changed(db::CellDef& def, const db::TileChange& change) {
  note(def);
  if (next_ != nullptr) {
    next_->tile_changed(def, change);
  }
}

void ChangeTracker::split_changed(db::CellDef& def, const db::SplitChange& change) {
  note(def);
  if (next_ != nullptr) {
    next_->split_changed(def, change);
  }
}

void ChangeTracker::label_put(db::CellDef& def, const db::Label& label) {
  note(def);
  if (next_ != nullptr) {
    next_->label_put(def, label);
  }
}

void ChangeTracker::label_erased(db::CellDef& def, const db::Label& label) {
  note(def);
  if (next_ != nullptr) {
    next_->label_erased(def, label);
  }
}

void ChangeTracker::use_placed(db::CellDef& parent, const db::CellUse& use) {
  note(parent);
  if (next_ != nullptr) {
    next_->use_placed(parent, use);
  }
}

void ChangeTracker::use_deleted(db::CellDef& parent, const db::CellUse& use) {
  note(parent);
  if (next_ != nullptr) {
    next_->use_deleted(parent, use);
  }
}

void ChangeTracker::use_id_cleared(db::CellDef& parent, const db::CellUse& use, std::string_view old_id) {
  note(parent);
  if (next_ != nullptr) {
    next_->use_id_cleared(parent, use, old_id);
  }
}

void ChangeTracker::use_id_set(db::CellDef& parent, const db::CellUse& use, std::string_view new_id) {
  note(parent);
  if (next_ != nullptr) {
    next_->use_id_set(parent, use, new_id);
  }
}

void ChangeTracker::use_locked(db::CellDef& parent, const db::CellUse& use, bool locked) {
  note(parent);
  if (next_ != nullptr) {
    next_->use_locked(parent, use, locked);
  }
}

void ChangeTracker::modified_changed(db::CellDef& def, bool was_modified) {
  // Not a change of the cell's contents: an edit that sets the flag is
  // noted by its own report, and `save` clearing it changes nothing a
  // resource shows.
  if (next_ != nullptr) {
    next_->modified_changed(def, was_modified);
  }
}

void ChangeTracker::property_changed(db::CellDef& def, std::string_view name,
                                     const std::optional<db::PropertyValue>& old_value,
                                     const std::optional<db::PropertyValue>& new_value) {
  note(def);
  if (next_ != nullptr) {
    next_->property_changed(def, name, old_value, new_value);
  }
}

void ChangeTracker::cell_removed(db::CellDef& def) {
  {
    const std::lock_guard lock{mutex_};
    touched_.erase(def.name());
    last_ = nullptr;  // the address may be reused by a new definition
    removed_ = true;
  }
  if (next_ != nullptr) {
    next_->cell_removed(def);
  }
}

}  // namespace hefesto::mcp::resources

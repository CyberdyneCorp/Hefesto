// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The tile streams of the sky130 tiled fill (see tile_store.hpp;
// Q-TAPEOUT-47).
//
// Owner: SKYFILL.

#include "hefesto/tapeout/fill/sky130/tile_store.hpp"

#include <utility>

namespace hefesto::tapeout::fill {

TileStore::TileStore(platform::FileSystem& base, platform::Path folder, std::uint64_t spill_bytes)
    : base_(base), folder_(std::move(folder).lexically_normal()), spill_bytes_(spill_bytes) {}

TileStore::~TileStore() { clear(); }

bool TileStore::owns(const platform::Path& path) const {
  return path.lexically_normal().parent_path() == folder_;
}

platform::Path TileStore::key(const platform::Path& path) const { return path.lexically_normal(); }

std::uint64_t TileStore::memory_bytes() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return memory_total_;
}

std::vector<platform::Path> TileStore::spilled() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return {spilled_.begin(), spilled_.end()};
}

void TileStore::clear() {
  const std::lock_guard<std::mutex> lock(mutex_);
  for (const platform::Path& path : spilled_) {
    (void)base_.remove(path);
  }
  spilled_.clear();
  memory_.clear();
  memory_total_ = 0;
}

diag::Outcome<std::string> TileStore::read(const platform::Path& path) {
  if (owns(path)) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto found = memory_.find(key(path));
    if (found != memory_.end()) {
      return found->second;
    }
  }
  return base_.read(path);
}

diag::Status TileStore::write_atomic(const platform::Path& path, std::string_view data) {
  if (!owns(path)) {
    return base_.write_atomic(path, data);
  }
  const platform::Path k = key(path);
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto found = memory_.find(k);
    const std::uint64_t old = found != memory_.end() ? found->second.size() : 0;
    if (memory_total_ - old + data.size() <= spill_bytes_) {
      memory_total_ = memory_total_ - old + data.size();
      memory_[k] = std::string{data};
      return diag::Done{};
    }
    if (found != memory_.end()) {
      memory_total_ -= old;
      memory_.erase(found);
    }
    spilled_.insert(k);
  }
  // Past the threshold: the project cache on the base file system.
  if (diag::Status made = base_.create_directories(folder_); !made.ok()) {
    return made;
  }
  return base_.write_atomic(k, data);
}

diag::Status TileStore::append(const platform::Path& path, std::string_view data) {
  if (!owns(path)) {
    return base_.append(path, data);
  }
  diag::Outcome<std::string> old = exists(path) ? read(path) : diag::Outcome<std::string>{std::string{}};
  if (!old.ok()) {
    return old.error();
  }
  return write_atomic(path, old.value() + std::string{data});
}

bool TileStore::exists(const platform::Path& path) {
  if (owns(path)) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (memory_.contains(key(path))) {
      return true;
    }
  }
  return base_.exists(path);
}

diag::Outcome<std::uint64_t> TileStore::size(const platform::Path& path) {
  if (owns(path)) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto found = memory_.find(key(path));
    if (found != memory_.end()) {
      return std::uint64_t{found->second.size()};
    }
  }
  return base_.size(path);
}

diag::Outcome<std::vector<platform::Path>> TileStore::list(const platform::Path& directory) {
  diag::Outcome<std::vector<platform::Path>> listed = base_.list(directory);
  if (directory.lexically_normal() != folder_) {
    return listed;
  }
  std::set<platform::Path> all;
  if (listed.ok()) {
    all.insert(listed.value().begin(), listed.value().end());
  }
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& entry : memory_) {
      all.insert(entry.first);
    }
  }
  return std::vector<platform::Path>{all.begin(), all.end()};
}

diag::Status TileStore::create_directories(const platform::Path& directory) {
  if (directory.lexically_normal() == folder_) {
    return diag::Done{};  // created on the first spill only
  }
  return base_.create_directories(directory);
}

diag::Status TileStore::rename(const platform::Path& from, const platform::Path& to) {
  if (!owns(from) && !owns(to)) {
    return base_.rename(from, to);
  }
  diag::Outcome<std::string> data = read(from);
  if (!data.ok()) {
    return data.error();
  }
  if (diag::Status written = write_atomic(to, data.value()); !written.ok()) {
    return written;
  }
  return remove(from);
}

diag::Status TileStore::remove(const platform::Path& path) {
  if (owns(path)) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto found = memory_.find(key(path));
    if (found != memory_.end()) {
      memory_total_ -= found->second.size();
      memory_.erase(found);
      return diag::Done{};
    }
    spilled_.erase(key(path));
  }
  return base_.remove(path);
}

}  // namespace hefesto::tapeout::fill

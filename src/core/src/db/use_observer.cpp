// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The instance observer list (hefesto/db/use_observer.hpp; hook H6 of
// openspec/changes/m10-digital-flow design D3).

#include "hefesto/db/use_observer.hpp"

#include <atomic>
#include <map>
#include <mutex>
#include <utility>

namespace hefesto::db {

namespace {

struct ObserverList {
  std::mutex mutex;
  std::map<std::string, UseObserver, std::less<>> by_key;
  std::atomic<std::size_t> count{0};  // lets notify skip the lock when empty
};

ObserverList& observers() {
  static ObserverList list;
  return list;
}

}  // namespace

void set_use_observer(std::string key, UseObserver observer) {
  ObserverList& list = observers();
  const std::lock_guard lock{list.mutex};
  list.by_key.insert_or_assign(std::move(key), std::move(observer));
  list.count = list.by_key.size();
}

void clear_use_observer(std::string_view key) {
  ObserverList& list = observers();
  const std::lock_guard lock{list.mutex};
  if (const auto it = list.by_key.find(key); it != list.by_key.end()) {
    list.by_key.erase(it);
  }
  list.count = list.by_key.size();
}

std::vector<diag::Diagnostic> notify_use_change(const UseChange& change) {
  ObserverList& list = observers();
  std::vector<diag::Diagnostic> notes;
  if (list.count.load() == 0) {
    return notes;
  }
  std::vector<UseObserver> copy;
  {
    const std::lock_guard lock{list.mutex};
    for (const auto& entry : list.by_key) {
      copy.push_back(entry.second);
    }
  }
  for (const UseObserver& observer : copy) {
    if (auto note = observer ? observer(change) : std::nullopt) {
      notes.push_back(std::move(*note));
    }
  }
  return notes;
}

}  // namespace hefesto::db

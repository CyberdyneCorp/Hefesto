// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The read-only explainer list (hefesto/db/read_only_hook.hpp; hook H3 of
// openspec/changes/m10-digital-flow design D3).

#include "hefesto/db/read_only_hook.hpp"

#include <map>
#include <mutex>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"

namespace hefesto::db {

namespace {

struct ExplainerList {
  std::mutex mutex;
  std::map<std::string, ReadOnlyExplainer, std::less<>> by_key;
};

ExplainerList& explainers() {
  static ExplainerList list;
  return list;
}

}  // namespace

void set_read_only_explainer(std::string key, ReadOnlyExplainer explainer) {
  ExplainerList& list = explainers();
  const std::lock_guard lock{list.mutex};
  list.by_key.insert_or_assign(std::move(key), std::move(explainer));
}

void clear_read_only_explainer(std::string_view key) {
  ExplainerList& list = explainers();
  const std::lock_guard lock{list.mutex};
  if (const auto it = list.by_key.find(key); it != list.by_key.end()) {
    list.by_key.erase(it);
  }
}

std::optional<diag::Diagnostic> explain_read_only(const CellDef& def) {
  if (!def.flags().no_edit) {
    return std::nullopt;
  }
  std::vector<ReadOnlyExplainer> copy;
  {
    ExplainerList& list = explainers();
    const std::lock_guard lock{list.mutex};
    for (const auto& entry : list.by_key) {
      copy.push_back(entry.second);
    }
  }
  for (const ReadOnlyExplainer& explainer : copy) {
    if (auto answer = explainer ? explainer(def) : std::nullopt) {
      return answer;
    }
  }
  return std::nullopt;
}

}  // namespace hefesto::db

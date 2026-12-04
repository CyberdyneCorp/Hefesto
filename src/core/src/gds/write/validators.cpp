// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The pre-write validator list of `gds write` (hook H4;
// hefesto/gds/write/validators.hpp).
//
// Owner: GDSW.

#include "hefesto/gds/write/validators.hpp"

#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace hefesto::gds {

namespace {

struct Registry {
  std::mutex mutex;
  std::map<std::string, PreWriteValidator> validators;
};

Registry& registry() {
  static Registry r;
  return r;
}

}  // namespace

void register_pre_write_validator(const std::string& id, PreWriteValidator validator) {
  Registry& r = registry();
  const std::lock_guard lock(r.mutex);
  r.validators[id] = std::move(validator);
}

void unregister_pre_write_validator(const std::string& id) {
  Registry& r = registry();
  const std::lock_guard lock(r.mutex);
  r.validators.erase(id);
}

diag::Status run_pre_write_validators(editor::EditorState& editor, const db::CellDef& root) {
  std::vector<PreWriteValidator> validators;
  {
    Registry& r = registry();
    const std::lock_guard lock(r.mutex);
    for (const auto& entry : r.validators) {
      validators.push_back(entry.second);
    }
  }
  for (const PreWriteValidator& validator : validators) {
    if (auto status = validator(editor, root); !status) {
      return status;
    }
  }
  return diag::Done{};
}

}  // namespace hefesto::gds

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A file-versions service over a FileSystem, for tests: stamps are the file's
// content, and conflict versions are what the test puts in `conflicts`.

#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/file_versions.hpp"

namespace hefesto::collab::test {

class FakeVersions final : public platform::FileVersions {
 public:
  explicit FakeVersions(platform::FileSystem& files) : files_(files) {}

  platform::FileStamp stamp(const platform::Path& path) override {
    auto text = files_.read(path);
    platform::FileStamp out;
    if (text.ok()) {
      out.exists = true;
      out.size = text.value().size();
      out.sha256 = text.value();  // any function of the content
    }
    return out;
  }
  bool changed_since_load(const platform::Path& path, const platform::FileStamp& loaded) override {
    const auto now = stamp(path);
    return now.exists && !(now == loaded);
  }
  std::vector<platform::ConflictVersion> unresolved_conflicts(const platform::Path&) override { return conflicts; }
  diag::Status mark_resolved(const platform::Path&, const platform::ConflictVersion& version) override {
    resolved.push_back(version.id);
    std::erase_if(conflicts, [&](const auto& c) { return c.id == version.id; });
    return diag::Done{};
  }

  std::vector<platform::ConflictVersion> conflicts;
  std::vector<std::string> resolved;

 private:
  platform::FileSystem& files_;
};

}  // namespace hefesto::collab::test

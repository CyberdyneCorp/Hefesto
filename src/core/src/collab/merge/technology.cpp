// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The merge helper's technology lookup (Q-COLLAB-14, -27;
// openspec/changes/m10-diff-collab design D7 step 2).
//
// Owner: MERGE.

#include "hefesto/collab/merge/technology.hpp"

#include <optional>
#include <string>

namespace hefesto::collab {

namespace {

constexpr const char* kRepositoryMarker = ".git";

// The nearest folder from `dir` up to the repository root holding a
// project file.
std::optional<platform::Path> nearest_project(platform::FileSystem& fs, platform::Path dir) {
  while (!dir.empty()) {
    if (fs.exists(dir / std::string{app::kProjectFileName})) {
      return dir;
    }
    const platform::Path parent = dir.parent_path();
    if (fs.exists(dir / kRepositoryMarker) || parent == dir) {
      return std::nullopt;
    }
    dir = parent;
  }
  return std::nullopt;
}

std::optional<FoundTechnology> from_project(platform::FileSystem& fs, const TechnologyLookup& lookup) {
  const auto folder = nearest_project(fs, lookup.start);
  if (!folder || !lookup.pinned) {
    return std::nullopt;
  }
  const auto project = app::load_project(fs, *folder);
  if (!project.ok() || !project.value().pdk) {
    return std::nullopt;
  }
  const app::PdkPin& pin = *project.value().pdk;
  if (!lookup.tech_line.empty() && pin.variant != lookup.tech_line) {
    return std::nullopt;  // the project's PDK is not the files' technology (Q-COLLAB-27)
  }
  auto file = lookup.pinned(pin);
  if (!file.ok()) {
    return std::nullopt;
  }
  return FoundTechnology{file.value(), (*folder / std::string{app::kProjectFileName}).string()};
}

}  // namespace

std::optional<FoundTechnology> find_merge_technology(platform::FileSystem& fs, const TechnologyLookup& lookup) {
  if (lookup.explicit_file) {
    return FoundTechnology{*lookup.explicit_file, "--tech"};
  }
  if (auto found = from_project(fs, lookup)) {
    return found;
  }
  if (lookup.store == nullptr || lookup.tech_line.empty()) {
    return std::nullopt;
  }
  auto file = lookup.store->find_technology(lookup.tech_line);
  if (!file.ok()) {
    return std::nullopt;
  }
  return FoundTechnology{file.value(), "PDK store"};
}

}  // namespace hefesto::collab

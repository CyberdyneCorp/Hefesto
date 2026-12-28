// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Which technology the merge helper uses (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", merge helper,
// technology; Q-COLLAB-14; openspec/changes/m10-diff-collab design D7
// step 2), in this order:
//   1. `--tech <file>`, an override (Q-COLLAB-14);
//   2. the nearest `hefesto.project` from the merged file's folder up to the
//      repository root (the folder holding `.git`), when it pins a PDK whose
//      variant is the files' tech line (Q-COLLAB-27): that pin's technology
//      from the PDK store;
//   3. the technology named by the files' tech line in the PDK store.
// Nothing found: the merge keeps ours with a `no-technology` conflict.
//
// Owner: MERGE.

#pragma once

#include <functional>
#include <optional>
#include <string>

#include "hefesto/app/project_file.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/storage.hpp"

namespace hefesto::collab {

struct TechnologyLookup {
  platform::Path start;                         // the merged file's folder
  std::string tech_line;                        // the files' tech line (may be empty)
  std::optional<platform::Path> explicit_file;  // `--tech`
  platform::PdkStore* store = nullptr;          // the PDK store; nullptr = none
  /// The technology file of a project's PDK pin; empty = pins are not
  /// resolved.
  std::function<diag::Outcome<platform::Path>(const app::PdkPin&)> pinned;
};

struct FoundTechnology {
  platform::Path file;
  std::string source;  // "--tech", "<folder>/hefesto.project", "PDK store"
};

/// The technology file to merge with; nullopt when there is none.
[[nodiscard]] std::optional<FoundTechnology> find_merge_technology(platform::FileSystem& fs,
                                                                   const TechnologyLookup& lookup);

}  // namespace hefesto::collab

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Dependency resolution and load order of a plugin set (capability
// plugin-packaging-and-distribution, Requirement "Dependency and version
// compatibility"; openspec/changes/m13-plugins design D8, task 6.2).
//
// resolve() is a pure, deterministic search over installed candidates that
// already pass rule 1 (host version and API; the Runtime filters them):
//   - rule 2: for each plugin id, the highest version satisfying every range
//     that names it (candidates are tried by version, highest first, ids in
//     code-point order, with backtracking);
//   - rule 3: one version per id;
//   - rule 4: the chosen graph is acyclic, otherwise PLUGIN-DEP-003 listing
//     the cycle from its smallest id;
//   - rule 5: the load order is topological, ties by id in code-point order.
// No assignment: PLUGIN-DEP-001 naming each conflicting requirement. Every
// candidate tried is one step; past ResolveLimits::max_steps (10 000) the
// search stops with PLUGIN-DEP-004. Nothing here changes any state.
//
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include <cstddef>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin/manifest/manifest.hpp"

namespace hefesto::plugin::registry {

/// One installed version of a plugin, with its dependency ranges.
struct Candidate {
  std::string id;
  manifest::SemVer version;
  std::vector<manifest::Dependency> dependencies;
};

/// A plugin the user asked for (enabled), with the versions acceptable.
struct Request {
  std::string id;
  manifest::Range range;     // `*` unless `--plugin <id>@<range>`
  std::string range_text = "*";
};

struct ResolveLimits {
  std::size_t max_steps = 10000;
};

struct Plan {
  std::map<std::string, manifest::SemVer, std::less<>> chosen;  // id -> version
  std::vector<std::string> order;                               // load order (dependencies first)
  std::size_t steps = 0;                                        // candidates tried
};

[[nodiscard]] hefesto::diag::Outcome<Plan> resolve(std::span<const Candidate> candidates, std::span<const Request> requests,
                                          const ResolveLimits& limits = {});

}  // namespace hefesto::plugin::registry

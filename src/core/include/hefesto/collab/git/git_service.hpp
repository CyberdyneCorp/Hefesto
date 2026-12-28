// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's read-only git service (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", desktop git;
// Q-COLLAB-15; openspec/changes/m10-diff-collab design D4, D9). The core
// declares the interface only; the POSIX implementation (round R3, GIT)
// runs git through platform::ProcessRunner with repository-configured
// programs disabled. No process header here (scripts/check_core_includes.py).
//
// Owner: GIT.

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::collab {

/// One commit of a cell's history (`log --format=%H%x00%an%x00%aI%x00%s`).
struct GitCommit {
  std::string hash;
  std::string author;
  std::string date;  // ISO 8601
  std::string subject;
};

class GitService {
 public:
  GitService() = default;
  GitService(const GitService&) = delete;
  GitService& operator=(const GitService&) = delete;
  GitService(GitService&&) = delete;
  GitService& operator=(GitService&&) = delete;
  virtual ~GitService() = default;

  /// `rev-parse --show-toplevel` of the folder holding `path`.
  [[nodiscard]] virtual diag::Outcome<std::string> toplevel(const std::string& path) = 0;
  /// The last `max` commits that touched `path`.
  [[nodiscard]] virtual diag::Outcome<std::vector<GitCommit>> log(const std::string& path, std::size_t max) = 0;
  /// The bytes of `path` at `rev` (`show <rev>:<path>`).
  [[nodiscard]] virtual diag::Outcome<std::string> show(const std::string& rev, const std::string& path) = 0;
  /// `git version` (COLLAB-GIT-001 below 2.25).
  [[nodiscard]] virtual diag::Outcome<std::string> version() = 0;
};

}  // namespace hefesto::collab

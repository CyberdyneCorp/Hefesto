// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The per-session COLLAB state, held by editor::EditorState::collab
// (openspec/changes/m10-diff-collab design D4, D11).
//
// Owner: GIT, SHELL.

#pragma once

#include <memory>

namespace hefesto::collab {

class GitService;
struct Comparison;

struct Session {
  /// The desktop's read-only git service (Q-COLLAB-15), installed by the
  /// shell. nullptr (hefesto-cli, iPadOS, tests): `git:` sides answer
  /// COLLAB-GIT-004.
  std::shared_ptr<GitService> git;
  /// Set by a shell that shows comparisons: `diff` then leaves its report
  /// and the text of both sides in `comparison` (cmd/comparison.hpp).
  bool keep_comparison = false;
  std::shared_ptr<const Comparison> comparison;
};

}  // namespace hefesto::collab

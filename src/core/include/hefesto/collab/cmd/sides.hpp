// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Side specifiers of `diff` and `hefesto-cli diff` (capability
// hefesto-collaboration-and-diff "Structural layout diff", output;
// Q-COLLAB-8; openspec/changes/m10-diff-collab design D4): cell files on
// disk (plain or gzip, through cell-io-safety's inflate cap), the empty side
// of the git driver (`/dev/null`), a file at a git revision through the
// desktop's git service, and the resolver that finds a file side's
// children for the `hier` and `flat` scopes: `<parent folder>/<use path>/
// <child>.mag`, or `<parent folder>/<child>.mag` without a path.
//
// Owner: DIFF.

#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/collab/diff/diff.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::collab {

/// The cell name of a cell file path: the last component without `.gz`
/// and `.mag`.
[[nodiscard]] std::string cell_name_of(const std::string& path);

/// The side read from the cell file `path` (`.mag` added when `path` does
/// not exist without it); COLLAB-DIFF-001 when it cannot be read. `fs` must
/// outlive the side (its resolver reads children through it).
[[nodiscard]] diag::Outcome<Side> file_side(platform::FileSystem& fs, const std::string& path, std::string label);

/// The empty side named `cell`.
[[nodiscard]] Side empty_side(std::string cell, std::string label);

class GitService;

/// `git:<revision>:<path>` taken apart.
struct GitSpecifier {
  std::string revision;
  std::string path;
};

/// COLLAB-DIFF-002 when `word` is not `git:<revision>:<path>`.
[[nodiscard]] diag::Outcome<GitSpecifier> parse_git_specifier(std::string_view word);

/// What stopped the read of a git side's child (a git call that hit its time
/// or output limit): the children then cannot be told from missing ones,
/// so the diff must not be reported.
using GitProblems = std::vector<diag::Diagnostic>;

/// The side read from the absolute path `path` at `revision` (`.mag` added
/// when it has no cell-file extension). COLLAB-DIFF-001 when the revision
/// or the file in it does not exist; the service's own diagnostic otherwise.
/// Children are read at the same revision; one whose recorded path is
/// absolute and outside the repository has no revision and is read from
/// disk through `fs`. `git` and `fs` must outlive the side.
[[nodiscard]] diag::Outcome<Side> git_side(GitService& git, platform::FileSystem& fs, const std::string& revision,
                                           const std::string& path, std::string label,
                                           std::shared_ptr<GitProblems> problems);

/// Finds children of file sides through `fs`.
[[nodiscard]] ChildResolver file_resolver(platform::FileSystem& fs);

}  // namespace hefesto::collab

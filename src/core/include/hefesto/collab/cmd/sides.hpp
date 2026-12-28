// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Side specifiers of `diff` and `hefesto-cli diff` (capability
// hefesto-collaboration-and-diff "Structural layout diff", output;
// Q-COLLAB-8; openspec/changes/m10-diff-collab design D4): cell files on
// disk (plain or gzip, through cell-io-safety's inflate cap), the empty side
// of the git driver (`/dev/null`), and the resolver that finds a file side's
// children for the `hier` and `flat` scopes: `<parent folder>/<use path>/
// <child>.mag`, or `<parent folder>/<child>.mag` without a path.
//
// Owner: DIFF.

#pragma once

#include <string>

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

/// Finds children of file sides through `fs`.
[[nodiscard]] ChildResolver file_resolver(platform::FileSystem& fs);

}  // namespace hefesto::collab

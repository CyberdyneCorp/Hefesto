// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Editing operations behind the `schematic` command
// (openspec/changes/m8-schematic design.md D11, "Area contracts" EDIT;
// capability schematic-editing "Document model": every editing operation
// goes through the command API so that it is scripted, logged and
// replayed, one undo step each).
//
// EDIT implements one handler per editing option of schematic-command
// "Subcommand table"; CMD's `schematic` dispatcher looks options up here.
// A handler reaches the session through CommandContext::editor()->schem.
//
// Owner: EDIT.

#pragma once

#include <deque>
#include <span>
#include <string_view>
#include <vector>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/schem/edit/hier_path.hpp"
#include "hefesto/schem/session.hpp"

namespace hefesto::schem {

struct EditOperation {
  std::string_view option;  // the `schematic` option, e.g. "rotate"
  cmd::Handler handler;
};

/// The editing operations, sorted by option name.
[[nodiscard]] std::span<const EditOperation> edit_operations();

/// The levels of `path` counted from the top of the active document's
/// hierarchy (the document the session's descents start from, else the
/// active document), walked through the instances as `descend` resolves
/// them, whether or not the session has descended there: an element names
/// an instance or one element of a vector instance; its schematic is the
/// open document of that file, else the file read into `loaded` (not
/// opened in the session). Empty when an element cannot be walked, when
/// there is no active document, or when the path is deeper than descending
/// allows ("Simulator vector names", `schematic vector -path`).
[[nodiscard]] std::vector<PathLevel> walk_hierarchy_path(cmd::CommandContext& ctx, const HierPath& path,
                                                         std::deque<OpenDocument>& loaded);

}  // namespace hefesto::schem

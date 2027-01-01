// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Copies of cell files that a conflict resolution is about to replace
// (capability hefesto-collaboration-and-diff "Document sync"; Q-COLLAB-34).
// They live with the crash backups, in the user's state folder and not in
// the project, so that neither a cell search nor git ever sees them:
//
//   <state>/hefesto/replaced-files/inv-<random>/inv.mag.replaced
//
// Each copy has a new private folder, so none replaces an earlier one. They
// are never removed by Hefesto. Plain saves make none.
//
// Owner: SYNC.

#pragma once

#include <optional>

#include "hefesto/cell/search_path.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::cell {

struct CellSession;

/// Copies the bytes `file` holds now and returns where; nullopt when there
/// is no such file, and so nothing to lose. COLLAB-SYNC-003 when the copy
/// cannot be made: the caller then must not replace the file.
[[nodiscard]] diag::Outcome<std::optional<platform::Path>> keep_replaced_file(platform::FileSystem& files,
                                                                              CellSession& session,
                                                                              const PathVariables& vars,
                                                                              const platform::Path& file);

}  // namespace hefesto::cell

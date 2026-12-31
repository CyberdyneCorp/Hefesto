// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook C1 (capability hefesto-collaboration-and-diff "Document sync";
// Q-COLLAB-20; openspec/changes/m10-diff-collab design D3, D10): the stamp
// of each cell file taken when the session loads or saves it, and the check
// that refuses to overwrite a file another program changed since. Without
// a FileVersions service (hefesto-cli, the tests) every function does
// nothing.
//
// Owner: SYNC.

#pragma once

#include <map>
#include <memory>
#include <string>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_versions.hpp"

namespace hefesto::cell {

class FileHost;

struct DiskChanges {
  std::unique_ptr<platform::FileVersions> service;  // installed by the shell
  std::map<std::string, platform::FileStamp> stamps;  // by absolute path
};

/// Records the state of `file` now: call it before reading the file (a
/// change made meanwhile then counts as one), after writing it, and when
/// the user keeps their own version ("Keep mine").
void record_disk_stamp(DiskChanges& disk, FileHost& host, const platform::Path& file);

/// True when `file` was stamped and its content on disk differs since.
[[nodiscard]] bool changed_on_disk(DiskChanges& disk, FileHost& host, const platform::Path& file);

/// The refusal of a save of `cell` over `file`: COLLAB-SYNC-001 when
/// changed_on_disk().
[[nodiscard]] diag::Status refuse_changed_on_disk(DiskChanges& disk, FileHost& host, const std::string& cell,
                                                  const platform::Path& file);

}  // namespace hefesto::cell

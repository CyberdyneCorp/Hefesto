// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SYNC (openspec/changes/m10-diff-collab design D3, hook C1).

#include "hefesto/cell/disk_changes.hpp"

#include <string>

#include "hefesto/cell/host.hpp"
#include "hefesto/collab/codes.hpp"

namespace hefesto::cell {

namespace {

platform::Path absolute(FileHost& host, const platform::Path& file) {
  return (file.is_absolute() ? file : host.current_directory() / file).lexically_normal();
}

}  // namespace

void record_disk_stamp(DiskChanges& disk, FileHost& host, const platform::Path& file) {
  if (disk.service != nullptr) {
    const platform::Path path = absolute(host, file);
    disk.stamps[path.generic_string()] = disk.service->stamp(path);
  }
}

bool changed_on_disk(DiskChanges& disk, FileHost& host, const platform::Path& file) {
  if (disk.service == nullptr) {
    return false;
  }
  const platform::Path path = absolute(host, file);
  const auto known = disk.stamps.find(path.generic_string());
  return known != disk.stamps.end() && disk.service->changed_since_load(path, known->second);
}

diag::Status refuse_changed_on_disk(DiskChanges& disk, FileHost& host, const std::string& cell,
                                    const platform::Path& file) {
  if (!changed_on_disk(disk, host, file)) {
    return diag::Done{};
  }
  return diag::make(collab::codes::kSyncChanged,
                    cell + ": " + file.generic_string() + " changed on disk since it was loaded; not written");
}

}  // namespace hefesto::cell

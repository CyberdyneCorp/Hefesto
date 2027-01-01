// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SYNC (Q-COLLAB-34; see replaced_files.hpp).

#include "hefesto/cell/replaced_files.hpp"

#include <cstdint>
#include <string>

#include "hefesto/cell/host.hpp"
#include "hefesto/cell/io_safety.hpp"
#include "hefesto/cell/session.hpp"
#include "hefesto/collab/codes.hpp"

namespace hefesto::cell {

namespace {

constexpr std::uint32_t kPrivateFolder = 0700U;

/// Beside the platform's crash backups; empty without a home directory.
platform::Path platform_folder(const PathVariables& vars) {
#if defined(__APPLE__)
  constexpr bool kApple = true;
#else
  constexpr bool kApple = false;
#endif
  const std::string home = vars.home().value_or("");
  const auto xdg = vars.get("XDG_STATE_HOME");
  if (home.empty() && (kApple || !xdg || xdg->empty())) {
    return {};
  }
  return crash_backup_directory(kApple, xdg, home).parent_path() / (kApple ? "ReplacedFiles" : "replaced-files");
}

diag::Diagnostic refused(const platform::Path& file, const std::string& why) {
  return diag::make(collab::codes::kSyncBackup, "The current " + file.generic_string() +
                                                    " cannot be backed up, so it is not replaced: " + why);
}

}  // namespace

diag::Outcome<std::optional<platform::Path>> keep_replaced_file(platform::FileSystem& files, CellSession& session,
                                                                const PathVariables& vars,
                                                                const platform::Path& file) {
  if (!files.exists(file)) {
    return std::optional<platform::Path>{};
  }
  const platform::Path folder = session.replaced_directory.empty() ? platform_folder(vars) : session.replaced_directory;
  if (folder.empty()) {
    return refused(file, "HOME is not set");
  }
  const auto bytes = files.read(file);
  if (!bytes.ok()) {
    return refused(file, bytes.error().text);
  }
  if (auto made = files.create_directories(folder); !made.ok()) {
    return refused(file, made.error().text);
  }
  (void)session.file_host().set_permissions(folder, kPrivateFolder);
  const auto own = files.create_private_directory(folder, file.stem().string() + "-");
  if (!own.ok()) {
    return refused(file, own.error().text);
  }
  const platform::Path copy = own.value() / (file.filename().string() + ".replaced");
  if (auto written = files.write_atomic(copy, bytes.value()); !written.ok()) {
    return refused(file, written.error().text);
  }
  const auto size = files.size(copy);
  if (!size.ok() || size.value() != bytes.value().size()) {
    return refused(file, "the copy " + copy.generic_string() + " is incomplete");
  }
  return std::optional<platform::Path>{copy};
}

}  // namespace hefesto::cell

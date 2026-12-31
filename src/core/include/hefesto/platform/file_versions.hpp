// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The file-versions service (capability hefesto-collaboration-and-diff
// "Document sync"; Q-COLLAB-20; openspec/changes/m10-diff-collab design D4,
// D10): notices that a file changed on disk since it was loaded, and lists
// the unresolved conflict versions the platform keeps (macOS and iPadOS;
// none elsewhere). The core declares the interface; hosts implement it
// (src/platform_posix). hefesto-cli and the tests install none, and then
// nothing is checked.
//
// Owner: SYNC.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::platform {

/// A file's state when it was loaded or saved.
struct FileStamp {
  bool exists = false;
  std::uint64_t size = 0;
  std::int64_t modified_ns = 0;  // modification time, nanoseconds since the Unix epoch
  std::string sha256;            // of the content, 64 lower-case hex digits; empty when unreadable
  friend bool operator==(const FileStamp&, const FileStamp&) = default;
};

/// A version of a file that the platform kept because two devices changed
/// it at the same time.
struct ConflictVersion {
  std::string id;        // the platform's identifier
  std::string device;    // the saving device's name; empty when unknown
  std::int64_t modified_ns = 0;
  Path content;          // a file that holds this version's bytes
};

class FileVersions {
 public:
  FileVersions() = default;
  FileVersions(const FileVersions&) = delete;
  FileVersions& operator=(const FileVersions&) = delete;
  virtual ~FileVersions() = default;

  /// The state of `path` now; `exists` is false for a missing file.
  [[nodiscard]] virtual FileStamp stamp(const Path& path) = 0;
  /// True when `path` exists and its content differs from `loaded`'s. Size
  /// and modification time are compared first; the content is hashed only
  /// when one of them differs, so a file rewritten with the same bytes is
  /// not a change. A file that is gone is not one either: a save then
  /// overwrites nothing.
  [[nodiscard]] virtual bool changed_since_load(const Path& path, const FileStamp& loaded) = 0;
  /// The conflict versions of `path` not yet resolved; empty off Apple
  /// platforms.
  [[nodiscard]] virtual std::vector<ConflictVersion> unresolved_conflicts(const Path& path) = 0;
  /// Marks `version` resolved and lets the platform drop it. Called only
  /// after the user's resolution was saved.
  [[nodiscard]] virtual diag::Status mark_resolved(const Path& path, const ConflictVersion& version) = 0;
};

}  // namespace hefesto::platform

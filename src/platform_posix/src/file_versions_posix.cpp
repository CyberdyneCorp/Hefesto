// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SYNC (openspec/changes/m10-diff-collab design D10).

#include <sys/stat.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/pdk/sha256.hpp"
#include "hefesto/platform_posix/file_versions.hpp"

namespace hefesto::platform_posix {

namespace {

using platform::FileStamp;

/// Existence, size and modification time, without the hash.
FileStamp status_of(const platform::Path& path) {
  struct stat st {};
  if (::stat(path.c_str(), &st) != 0) {
    return {};
  }
#if defined(__APPLE__)
  const struct timespec& ts = st.st_mtimespec;
#else
  const struct timespec& ts = st.st_mtim;
#endif
  constexpr std::int64_t kNanos = 1000000000;
  FileStamp stamp;
  stamp.exists = true;
  stamp.size = static_cast<std::uint64_t>(st.st_size);
  stamp.modified_ns = static_cast<std::int64_t>(ts.tv_sec) * kNanos + static_cast<std::int64_t>(ts.tv_nsec);
  return stamp;
}

std::string hash_of(const platform::Path& path) {
  auto hash = pdk::sha256_file_hex(path);
  return hash.ok() ? std::move(hash).value() : std::string{};
}

class PosixFileVersions final : public platform::FileVersions {
 public:
  FileStamp stamp(const platform::Path& path) override {
    // The status is read first: a write between the two steps leaves an
    // older time beside the newer hash, so the next check hashes again.
    FileStamp out = status_of(path);
    if (out.exists) {
      out.sha256 = hash_of(path);
    }
    return out;
  }

  bool changed_since_load(const platform::Path& path, const FileStamp& loaded) override {
    const FileStamp now = status_of(path);
    if (!now.exists || (loaded.exists && now.size == loaded.size && now.modified_ns == loaded.modified_ns)) {
      return false;
    }
    if (!loaded.exists || now.size != loaded.size) {
      return true;
    }
    const std::string hash = hash_of(path);
    return hash.empty() || hash != loaded.sha256;  // unreadable: assume the worst
  }

  std::vector<platform::ConflictVersion> unresolved_conflicts(const platform::Path&) override { return {}; }

  diag::Status mark_resolved(const platform::Path&, const platform::ConflictVersion&) override { return diag::Done{}; }
};

}  // namespace

std::unique_ptr<platform::FileVersions> make_file_versions() {
  return std::make_unique<PosixFileVersions>();
}

}  // namespace hefesto::platform_posix

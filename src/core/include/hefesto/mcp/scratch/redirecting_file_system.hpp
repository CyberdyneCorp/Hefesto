// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Headless scratch mode (capability agent-mcp-server "Scratch-session
// isolation"; Q-AGENT-20; openspec/changes/m11-agent-mcp-server design D15):
// a file system in front of the session's sandboxed one that sends every
// write under the project folder to
// `<project>/.hefesto/mcp/scratch/<session id>/<relative path>` and reads a
// path from there when the scratch folder holds it, so the agent sees what
// it saved and never changes a project file. A project file the session
// removes or moves away stays on disk and is hidden from the session (a
// whiteout), so a save that first moves the old file aside sees no file to
// overwrite. Paths outside the project pass through unchanged (the base file
// system decides on them).
//
// Owner: SCRATCH (design D3; round 1 headless only).

#pragma once

#include <mutex>
#include <optional>
#include <set>
#include <string_view>
#include <vector>

#include "hefesto/platform/file_system.hpp"

namespace hefesto::mcp::scratch {

/// `<project>/.hefesto/mcp/scratch/<session>/<rel>` (design D4).
[[nodiscard]] platform::Path scratch_path(const platform::Path& project, std::string_view session,
                                          const platform::Path& rel);

/// The scratch folder of one session: `<project>/.hefesto/mcp/scratch/<session>`.
[[nodiscard]] platform::Path scratch_root(const platform::Path& project, std::string_view session);

/// True for a session id usable as one path component: 1 to 64 characters
/// of [A-Za-z0-9._-], not "." or "..".
[[nodiscard]] bool valid_session_id(std::string_view session) noexcept;

class RedirectingFileSystem final : public platform::FileSystem {
 public:
  /// `base` is not owned. `project` is the project folder (absolute; its
  /// canonical form is used when it exists); `session` must satisfy
  /// valid_session_id().
  RedirectingFileSystem(platform::FileSystem& base, const platform::Path& project, std::string_view session);

  diag::Outcome<std::string> read(const platform::Path& path) override;
  diag::Outcome<std::string> read_at_most(const platform::Path& path, std::size_t max_bytes) override;
  diag::Outcome<std::size_t> read_range(const platform::Path& path, std::uint64_t offset,
                                        std::span<std::byte> out) override;
  [[nodiscard]] bool ranged_reads() const noexcept override { return base_.ranged_reads(); }
  platform::StreamRead read_stream(const platform::Path& path) override;
  diag::Status write_atomic(const platform::Path& path, std::string_view data) override;
  diag::Status write_atomic_stream(const platform::Path& path, const platform::ChunkProducer& produce) override;
  diag::Status append(const platform::Path& path, std::string_view data) override;
  bool exists(const platform::Path& path) override;
  diag::Outcome<std::uint64_t> size(const platform::Path& path) override;
  diag::Outcome<std::vector<platform::Path>> list(const platform::Path& directory) override;
  diag::Status create_directories(const platform::Path& directory) override;
  diag::Status rename(const platform::Path& from, const platform::Path& to) override;
  diag::Status remove(const platform::Path& path) override;
  std::optional<std::filesystem::file_time_type> modified_time(const platform::Path& path) override;

  /// The scratch folder of this session.
  [[nodiscard]] const platform::Path& root() const noexcept { return root_; }
  /// The scratch copy of `path` when `path` lies under the project folder
  /// (and not already in the scratch folder); nullopt otherwise.
  [[nodiscard]] std::optional<platform::Path> redirect(const platform::Path& path) const;

 private:
  /// The path a read of `path` uses: its scratch copy when that exists.
  [[nodiscard]] platform::Path read_path(const platform::Path& path);
  /// The path a write of `path` uses, with its parent folder created.
  [[nodiscard]] diag::Outcome<platform::Path> write_path(const platform::Path& path);
  [[nodiscard]] bool is_hidden(const platform::Path& copy) const;
  void set_hidden(const platform::Path& copy, bool hidden);

  platform::FileSystem& base_;
  platform::Path project_;  // absolute, normalized
  platform::Path root_;     // the session's scratch folder
  mutable std::mutex mutex_;
  /// Scratch paths of project files removed or moved away in this session:
  /// the project file stays on disk but the session no longer sees it.
  std::set<platform::Path> hidden_;
};

}  // namespace hefesto::mcp::scratch

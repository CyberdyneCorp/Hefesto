// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// AtomicPackageWriter (capability tapeout-shuttle-packages "Package layout
// templates", "Package input limits"; design D9; Q-TAPEOUT-30, -155, -160):
// - each file is written to `<name>.hefesto-tmp` in its folder (created
//   exclusively) and renamed over the final name;
// - before anything is created, `lstat` is applied to the target folder and
//   to every component of the relative path: a symbolic link anywhere stops
//   the write (TAPEOUT-SHUTTLE-303) and nothing is created;
// - nothing is ever deleted except the writer's own temporary files and the
//   earlier MANIFEST.sha256, which is removed before the first file is
//   written so an interrupted re-export never leaves a manifest naming
//   partial content (Q-TAPEOUT-155);
// - MANIFEST.sha256 is written last, by commit_manifest(). A writer
//   destroyed before commit_manifest() removes its temporary files and
//   leaves no manifest.
//
// Owner: PACKAGE.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::tapeout::shuttle {

/// A file the writer has written.
struct WrittenFile {
  std::string path;    // relative to the package folder
  std::string sha256;  // hex
  std::uint64_t size = 0;

  friend bool operator==(const WrittenFile&, const WrittenFile&) = default;
};

/// What the manifest's first line names: `# hefesto shuttle manifest <id>@<version>`.
struct ManifestHeader {
  std::string profile_id;
  std::uint32_t profile_version = 0;

  friend bool operator==(const ManifestHeader&, const ManifestHeader&) = default;
};

/// The suffix of the writer's temporary files.
inline constexpr std::string_view kTemporarySuffix = ".hefesto-tmp";

class AtomicPackageWriter {
 public:
  AtomicPackageWriter(std::filesystem::path folder, ManifestHeader header);
  AtomicPackageWriter(const AtomicPackageWriter&) = delete;
  AtomicPackageWriter& operator=(const AtomicPackageWriter&) = delete;
  ~AtomicPackageWriter();

  /// Checks that `relative_path` passes the path rules and that neither the
  /// folder nor any existing component is a symbolic link, without writing.
  [[nodiscard]] diag::Status check(std::string_view relative_path) const;

  /// Writes `bytes` to `relative_path` atomically.
  [[nodiscard]] diag::Outcome<diag::Done> write(std::string_view relative_path, std::string_view bytes);

  /// Lists an existing file (a template clone's own copy) in the manifest
  /// without rewriting it.
  [[nodiscard]] diag::Status keep(std::string_view relative_path);

  /// Writes MANIFEST.sha256 over every written file; returns its SHA-256.
  [[nodiscard]] diag::Outcome<std::string> commit_manifest();

  [[nodiscard]] const std::vector<WrittenFile>& written() const noexcept { return written_; }
  [[nodiscard]] const std::filesystem::path& folder() const noexcept { return folder_; }
  /// True once commit_manifest() wrote the manifest.
  [[nodiscard]] bool committed() const noexcept { return committed_; }

 private:
  [[nodiscard]] diag::Status write_file(std::string_view relative_path, std::string_view bytes);
  [[nodiscard]] diag::Status remove_earlier_manifest();
  void record(std::string_view relative_path, std::string_view bytes);

  std::filesystem::path folder_;
  ManifestHeader header_;
  std::vector<WrittenFile> written_;
  std::vector<std::filesystem::path> temporaries_;  // created and not yet renamed
  bool started_ = false;
  bool committed_ = false;
};

/// The SHA-256 of `bytes` as 64 lower-case hex digits.
[[nodiscard]] std::string sha256_hex(std::string_view bytes);

}  // namespace hefesto::tapeout::shuttle

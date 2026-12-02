// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// AtomicPackageWriter (capability tapeout-shuttle-packages "Package layout
// templates", "Package input limits"; design D9; Q-TAPEOUT-30): each file
// is written to `<name>.hefesto-tmp` in its folder and renamed; no path
// component may be a symbolic link; nothing is ever deleted except the
// writer's own temporary files; MANIFEST.sha256 is written last, by
// commit_manifest(). A writer destroyed before commit_manifest() removes its
// temporary files and leaves no manifest.
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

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
};

class AtomicPackageWriter {
 public:
  AtomicPackageWriter(std::filesystem::path folder, ManifestHeader header);
  AtomicPackageWriter(const AtomicPackageWriter&) = delete;
  AtomicPackageWriter& operator=(const AtomicPackageWriter&) = delete;
  ~AtomicPackageWriter();

  /// Writes `bytes` to `relative_path` atomically.
  [[nodiscard]] diag::Outcome<diag::Done> write(std::string_view relative_path, std::string_view bytes);

  /// Writes MANIFEST.sha256 over every written file; returns its SHA-256.
  [[nodiscard]] diag::Outcome<std::string> commit_manifest();

  [[nodiscard]] const std::vector<WrittenFile>& written() const noexcept { return written_; }

 private:
  std::filesystem::path folder_;
  ManifestHeader header_;
  std::vector<WrittenFile> written_;
};

}  // namespace hefesto::tapeout::shuttle

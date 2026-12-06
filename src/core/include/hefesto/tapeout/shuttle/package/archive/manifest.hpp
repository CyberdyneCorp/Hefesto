// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// MANIFEST.sha256 (capability tapeout-shuttle-packages "Package layout
// templates", "Package input limits"; design D9, D12): a first line
// `# hefesto shuttle manifest <profile>@<version>`, then one line
// `<sha256>  <path>` per written file, sorted by path bytes, LF line ends,
// as coreutils sha256sum prints them (TAPEOUT-SHUTTLE-14). A manifest read
// back is bounded to 1 MiB and 16 384 lines (Q-TAPEOUT-24).
//
// Owner: PACKAGE.

#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"

namespace hefesto::tapeout::shuttle {

/// The manifest's file name in the package root.
inline constexpr std::string_view kManifestName = "MANIFEST.sha256";
/// The prefix of the manifest's first line.
inline constexpr std::string_view kManifestHeaderPrefix = "# hefesto shuttle manifest ";

struct ManifestLimits {
  std::size_t max_bytes = std::size_t{1} << 20;
  std::size_t max_lines = 16384;
};

/// A manifest read back.
struct Manifest {
  ManifestHeader header;
  std::vector<WrittenFile> files;  // in file order (size unknown: 0)
};

/// The manifest text for `files` (sorted here; the input order is ignored).
[[nodiscard]] diag::Outcome<std::string> write_manifest(const ManifestHeader& header,
                                                        std::span<const WrittenFile> files);

/// Reads a Hefesto manifest; TAPEOUT-SHUTTLE-306 when it is over a limit,
/// has no Hefesto header or a malformed line.
[[nodiscard]] diag::Outcome<Manifest> read_manifest(std::string_view text, const ManifestLimits& limits = {});

}  // namespace hefesto::tapeout::shuttle

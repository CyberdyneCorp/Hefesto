// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The package `.zip` (capability tapeout-shuttle-packages "Package layout
// templates", "Package input limits"; design D9; Q-TAPEOUT-28): written by
// Hefesto on zlib, deflate level 6 (raw, method 8), entries sorted by path
// bytes, every time 1980-01-01 00:00, no extra fields, version made by 3.0
// Unix, mode 0644, MANIFEST.sha256 included, no ZIP64; refused past 65 535
// entries or 4 GiB before anything is written (and the temporary archive is
// removed if the compressed size passes the limit). The archive is written
// to `<zip>.hefesto-tmp` and renamed.
//
// Owner: PACKAGE.

#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::tapeout::shuttle {

/// Q-TAPEOUT-28 limits (smaller in tests).
struct ZipLimits {
  std::uint32_t max_entries = 65535;
  std::uint64_t max_bytes = 0xFFFFFFFFULL;  // the archive stays below 4 GiB
};

/// One archive entry: its path and its bytes.
struct ZipEntry {
  std::string path;
  std::string bytes;
};

/// The archive bytes for `entries` (sorted here); TAPEOUT-SHUTTLE-307/-308
/// at a limit, -309 when compression fails.
[[nodiscard]] diag::Outcome<std::string> build_zip(std::span<const ZipEntry> entries, const ZipLimits& limits = {});

/// Writes `zip_path` from the files `paths` (relative to `folder`).
[[nodiscard]] diag::Outcome<diag::Done> write_zip(const std::filesystem::path& folder,
                                                  std::span<const std::string> paths,
                                                  const std::filesystem::path& zip_path, const ZipLimits& limits = {});

}  // namespace hefesto::tapeout::shuttle

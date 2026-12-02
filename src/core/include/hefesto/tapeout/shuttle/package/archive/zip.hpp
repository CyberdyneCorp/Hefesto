// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The package `.zip` (capability tapeout-shuttle-packages "Package layout
// templates", "Package input limits"; design D9; Q-TAPEOUT-28): written by
// Hefesto on zlib, deflate level 6, entries sorted, time fixed at
// 1980-01-01 00:00, version made by 3.0 Unix, mode 0644, MANIFEST.sha256
// included, no ZIP64; refused past 65 535 entries or 4 GiB, before anything
// is written.
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

#pragma once

#include <filesystem>
#include <span>
#include <string>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::tapeout::shuttle {

/// Writes `zip_path` from the files `paths` (relative to `folder`).
[[nodiscard]] diag::Outcome<diag::Done> write_zip(const std::filesystem::path& folder,
                                                  std::span<const std::string> paths,
                                                  const std::filesystem::path& zip_path);

}  // namespace hefesto::tapeout::shuttle

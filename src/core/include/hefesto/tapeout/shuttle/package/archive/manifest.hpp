// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// MANIFEST.sha256 (capability tapeout-shuttle-packages "Package layout
// templates"; design D9): a first line `# hefesto shuttle manifest
// <profile>@<version>`, then one line `<sha256>  <path>` per written file,
// sorted by path bytes, LF line ends, as coreutils sha256sum prints them
// (TAPEOUT-SHUTTLE-14).
//
// Owner: PACKAGE (scaffold stub by SCAFFOLD).

#pragma once

#include <span>
#include <string>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"

namespace hefesto::tapeout::shuttle {

/// The manifest text for `files` (sorted here; the input order is ignored).
[[nodiscard]] diag::Outcome<std::string> write_manifest(const ManifestHeader& header,
                                                        std::span<const WrittenFile> files);

}  // namespace hefesto::tapeout::shuttle

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Whole-file reads of the package code (design D15): the size is taken
// first and the bytes come in one read, instead of a character iterator,
// which cost about as much per byte as the manifest hash (perf run
// 50279194556).
//
// Owner: PACKAGE.

#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace hefesto::tapeout::shuttle {

/// The bytes of the file at `path`; nullopt when it cannot be opened or
/// read to its end. A file that grows while it is read is read up to the
/// size it had when it was opened.
[[nodiscard]] std::optional<std::string> read_whole_file(const std::filesystem::path& path);

}  // namespace hefesto::tapeout::shuttle

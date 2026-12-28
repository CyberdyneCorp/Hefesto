// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli diff` (capability hefesto-collaboration-and-diff
// "Structural layout diff", "Git-friendly workflow" diff driver; Q-COLLAB-6,
// -8; openspec/changes/m10-diff-collab design D6, task 4.8):
//
//   hefesto-cli diff [--scope cell|hier|flat] [--metadata] [--json <file>] <a> <b>
//   hefesto-cli diff --git-driver <path> <old-file> <old-hex> <old-mode>
//                    <new-file> <new-hex> <new-mode>
//
// The text form goes to standard output, diagnostics to standard error.
// Exit status of the first form: 0 with no layout difference (metadata
// never counts), 1 with differences, 2 on a usage or read error. The git
// driver prints `diff --hefesto a/<path> b/<path>` and the text form when
// there is a difference, nothing otherwise, and exits 0 whenever it ran,
// because git treats a non-zero exit of an external diff as a failure; a
// usage error still exits 2. `/dev/null` is the empty side.
//
// Owner: DIFF.

#pragma once

#include <cstdio>
#include <span>
#include <string_view>

namespace hefesto::cli {

/// True when the first argument is `diff`.
[[nodiscard]] bool is_diff_command(std::span<const std::string_view> args) noexcept;

/// Runs `hefesto-cli diff` with the arguments after `diff`.
[[nodiscard]] int run_diff(std::span<const std::string_view> args, std::FILE* out, std::FILE* err);

}  // namespace hefesto::cli

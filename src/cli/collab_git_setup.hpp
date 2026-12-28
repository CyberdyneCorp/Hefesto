// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli git setup [--global]` (capability
// hefesto-collaboration-and-diff "Git-friendly workflow", setup;
// Q-COLLAB-16, -17; openspec/changes/m10-diff-collab task 5.8). In the
// repository of the current folder it appends, once each,
//   `*.mag diff=hefesto merge=hefesto` to `.gitattributes` and
//   `.hefesto/workspace.json` to `.gitignore`
// at the repository root, and sets the driver entries
//   diff.hefesto.command = hefesto-cli diff --git-driver
//   merge.hefesto.name   = Hefesto layout merge
//   merge.hefesto.driver = hefesto-cli merge %O %A %B %P
// in the repository's configuration, or in the user's global configuration
// with `--global` (outside a repository `--global` sets only those). Each
// change is printed on standard output; a second run changes nothing and
// says so. Exit 0, or 2 on a usage error, outside a repository without
// `--global`, or when git or a file fails. git is the user's, run as an
// argument vector with `core.fsmonitor` and hooks disabled.
//
// Owner: MERGE.

#pragma once

#include <cstdio>
#include <span>
#include <string_view>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/process_runner.hpp"

namespace hefesto::cli {

/// True when the arguments start with `git`.
[[nodiscard]] bool is_git_command(std::span<const std::string_view> args) noexcept;

/// Runs `hefesto-cli git` with the arguments after `git`, in the current
/// folder.
[[nodiscard]] int run_git(std::span<const std::string_view> args, std::FILE* out, std::FILE* err);

/// The same with `runner` and `fs`, in `folder`.
[[nodiscard]] int run_git(std::span<const std::string_view> args, std::FILE* out, std::FILE* err,
                          platform::ProcessRunner& runner, platform::FileSystem& fs, const platform::Path& folder);

}  // namespace hefesto::cli

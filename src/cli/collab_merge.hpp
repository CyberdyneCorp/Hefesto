// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli merge`, the three-way merge helper and git merge driver
// (capability hefesto-collaboration-and-diff "Git-friendly workflow", merge
// helper; Q-COLLAB-10, -12..-14; openspec/changes/m10-diff-collab design D7,
// tasks 5.5, 5.6):
//
//   hefesto-cli merge [--tech <file>] <base> <ours> <theirs> [<path>]
//
// git's `%O %A %B %P`. The result is written over <ours>. With conflicts,
// the sidecar `<path>.conflicts.json` (`<ours>.conflicts.json` without a
// path; Q-COLLAB-26) is written, one line per conflict goes to standard
// error, and the exit status is 1. Without conflicts a stale sidecar is
// removed and the exit status is 0. A usage or read error exits 2 with
// nothing written. The technology comes from `--tech`, else the nearest
// `hefesto.project`, else the PDK store by the files' tech line
// (collab/merge/technology.hpp).
//
// Owner: MERGE.

#pragma once

#include <cstdio>
#include <functional>
#include <span>
#include <string_view>

#include "hefesto/app/project_file.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/storage.hpp"

namespace hefesto::cli {

/// Where the merge helper looks technologies up (the session's PDK store in
/// hefesto-cli; tests pass their own).
struct MergeEnvironment {
  platform::PdkStore* store = nullptr;
  std::function<diag::Outcome<platform::Path>(const app::PdkPin&)> pinned;
};

/// True when the first argument is `merge`.
[[nodiscard]] bool is_merge_command(std::span<const std::string_view> args) noexcept;

/// Runs `hefesto-cli merge` with the arguments after `merge`, with the PDK
/// store of PDK_ROOT (else ~/.ciel).
[[nodiscard]] int run_merge(std::span<const std::string_view> args, std::FILE* out, std::FILE* err);

/// The same with `env`.
[[nodiscard]] int run_merge(std::span<const std::string_view> args, std::FILE* out, std::FILE* err,
                            const MergeEnvironment& env);

}  // namespace hefesto::cli

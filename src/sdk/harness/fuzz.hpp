// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `--fuzz-importer <format-id>` (task 16.2, PLUGIN-IO-03; Q-PLUGIN-67): a
// time-bounded mutation loop over one importer, run through the harness's
// own hefesto-cli session so the plugin is loaded, granted and called
// exactly as in a user's session (`import -format <id> <file>`). The loop
// runs in batches of at most 20 000 inputs or 30 s, each in a fresh session
// (bounding the session's undo and command history), and the corpus carries
// over between batches in the work folder. The run fails on a crash or a
// sanitizer report (the process ends), on a session past the watchdog, or on
// a batch that stops before its end; a refused input is not a failure.
// Deterministic for a given --seed and corpus, except for the time bound.
//
// Owner: HARNESS.

#pragma once

#include <cstdint>
#include <cstdio>

#include "options.hpp"
#include "plugin_dir.hpp"

namespace hefesto::plugin_test {

struct FuzzTotals {
  std::uint64_t runs = 0;
  std::uint64_t accepted = 0;
  std::uint64_t refused = 0;
  std::uint64_t corpus = 0;
  std::uint32_t batches = 0;
};

/// Runs the loop; prints one line per batch and the totals to `out`;
/// returns kExitPassed or kExitFailed.
[[nodiscard]] int run_fuzz(const Options& options, const PluginUnderTest& plugin, std::FILE* out);

}  // namespace hefesto::plugin_test

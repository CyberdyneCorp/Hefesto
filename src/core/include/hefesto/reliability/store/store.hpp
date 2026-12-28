// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reliability run folders (capability reliability-ir-drop, "Reliability
// run storage"; design D4, D8, D11): the area contract of the IR (writer)
// and VIS (reader) workstreams (round 2). Declared by the scaffold; answers
// CORE-NOTIMPL-016 until the workstreams land it.
//
// Owner: IR (writer), VIS (reader).

#pragma once

#include <cstdint>

#include <string>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/common.hpp"

namespace hefesto::reliability {

enum class RunKind : std::uint8_t { irdrop, em };

/// A run folder read back for a view.
struct StoredRun {
  std::string id;
  RunKind kind = RunKind::irdrop;
  std::string cell;
  platform::Path folder;
  bool stale = false;
};

/// Reads `run.json` and the CSV files of a run folder (REL-VIS-003,
/// REL-LIMIT-008).
[[nodiscard]] diag::Outcome<StoredRun> read_run(platform::FileSystem& files, const platform::Path& folder,
                                                const Limits& limits = {});

}  // namespace hefesto::reliability

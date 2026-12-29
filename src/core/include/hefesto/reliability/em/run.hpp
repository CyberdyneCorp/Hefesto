// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// EM runs on a session (capability reliability-em-check, "The emcheck
// command", "Branch current sources", "EM report file"; design D4, D9):
// the nets, the effective rule file, the branch currents of each net (the
// IR run for supply nets; a co-simulation job or redistribution for
// signal nets), the item checks, the grouped diagnostics and the run
// folder. The command layer (`emcheck`) parses options into EmOptions.
//
// Owner: EM.

#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/reliability/em/em.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::platform {
class TaskExecutor;
}

namespace hefesto::reliability {

struct EmOptions {
  std::string cell;               // empty: the edit cell
  std::vector<std::string> nets;  // `-net`
  bool supplies = false;          // `-supplies` (the default without -net and -all)
  bool all = false;               // `-all`
  std::optional<CurrentSource> source;
  std::string run;  // `-run`: an IR run id (empty: the newest non-stale one)
  std::string job;  // `-job` (empty: the newest completed job)
  std::optional<double> t1;
  std::optional<double> t2;
  std::optional<double> temp_c;  // nullopt: the setup file's, else the rule file's
  double warn_ratio = 0.8;
  platform::Path project;
  platform::Path app_storage = platform::Path{".hefesto-app"};
  std::optional<std::chrono::system_clock::time_point> start;
  std::uint64_t memory_budget = std::uint64_t{1} << 31;
  Limits limits;
  /// Added in R3 (task 6.6, 8.8): one line per phase; may be empty.
  std::function<void(const std::string&)> progress;
  /// Added in R3 (task 8.7): the executor the item metrics are computed on,
  /// by index range (design D9); nullptr: on the calling thread. The rows
  /// do not depend on it ("Determinism").
  platform::TaskExecutor* tasks = nullptr;
};

struct EmRun {
  std::string id;
  platform::Path folder;
  std::string cell;
  std::vector<ItemResult> items;
  std::optional<double> temp_c;  // the temperature used (nullopt: each rule's default)
  bool failures = false;
};

/// `emcheck`: checks and stores the run in `reliability/<run-id>/`.
[[nodiscard]] diag::Outcome<EmRun> run_emcheck(const EmOptions& options, editor::EditorState& editor,
                                               platform::FileSystem& files, diag::DiagnosticSink& sink,
                                               CancelToken cancel);

}  // namespace hefesto::reliability

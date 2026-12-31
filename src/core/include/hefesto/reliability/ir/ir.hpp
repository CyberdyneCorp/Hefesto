// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IR runs on a session (capability reliability-ir-drop, "The irdrop
// command", "Reliability run storage"; design D4, D8): supplies from the
// cell's ports, setup file and options; analysis networks from the cell's
// `.ext` file and layout; loads from a stored job (`sim`), estimates or a
// table; the analysis; and the run folder. The command layer (`irdrop`)
// parses options into IrOptions.
//
// Owner: IR.

#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/reliability/ir/analysis.hpp"
#include "hefesto/reliability/ir/supply.hpp"
#include "hefesto/reliability/network/network.hpp"
#include "hefesto/reliability/store/store.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::reliability {

enum class LoadSource : std::uint8_t { sim, cosim, estimate, table };

[[nodiscard]] std::string_view to_string(LoadSource source) noexcept;

struct IrOptions {
  std::string cell;                   // empty: the edit cell
  std::vector<SupplyRequest> nets;    // `-net` (and `-budget`)
  bool nets_given = false;            // `-net` restricts the supplies
  LoadSource source = LoadSource::sim;
  std::string job;                            // empty: the newest completed job
  /// `-prepare` with `-source cosim` ("Preparing a co-simulation"): the
  /// `irdrop` command prepares and runs the job first (R4, ir/cosim.hpp);
  /// run_irdrop and analyse_irdrop themselves refuse it (REL-CMD-001).
  bool prepare = false;
  std::map<std::string, double> currents;     // `-current <net>=<A>`
  std::string table;                          // `-table <file>`
  bool dynamic = false;
  std::optional<double> t1;
  std::optional<double> t2;
  std::optional<double> step;
  std::optional<Integration> method;
  /// The project folder (`reliability/`, `sim/` and the setup file live in
  /// it; empty: the working folder) and the app-storage fallback.
  platform::Path project;
  platform::Path app_storage = platform::Path{".hefesto-app"};
  /// The run's start time (tests); nullopt: now.
  std::optional<std::chrono::system_clock::time_point> start;
  std::uint64_t memory_budget = std::uint64_t{1} << 31;
  Limits limits;
  /// Added in R3 (task 6.6): one line per phase (`building network VDD
  /// (1/2)`, `solving`, `storing the run`); may be empty.
  std::function<void(const std::string&)> progress;
};

/// An IR run: its id and folder (empty when it was not stored), networks,
/// result and record.
struct IrRun {
  std::string id;
  platform::Path folder;
  std::string cell;
  std::vector<AnalysisNetwork> networks;  // parallel to result.supplies
  IrResult result;
  std::string job;         // `sim`: the job used
  std::string job_digest;  // SHA-256 of its result
  bool violations = false;
};

/// Analyses without storing (also used by `emcheck -source irdrop`).
[[nodiscard]] diag::Outcome<IrRun> analyse_irdrop(const IrOptions& options, editor::EditorState& editor,
                                                  platform::FileSystem& files, diag::DiagnosticSink& sink,
                                                  CancelToken cancel);

/// Whether a stored run is stale against the session now ("Reliability run
/// storage"): the saved files of the analysed hierarchy, the extract style,
/// the job's result, the setup file (and, for EM runs, the effective rule
/// file) compared with its record, or unsaved edits in the hierarchy.
[[nodiscard]] bool run_is_stale(const StoredRun& run, editor::EditorState& editor, platform::FileSystem& files,
                                const platform::Path& project);

/// `irdrop`: analyses and stores the run in `reliability/<run-id>/`.
[[nodiscard]] diag::Outcome<IrRun> run_irdrop(const IrOptions& options, editor::EditorState& editor,
                                              platform::FileSystem& files, diag::DiagnosticSink& sink,
                                              CancelToken cancel);

}  // namespace hefesto::reliability

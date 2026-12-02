// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `sim` command (openspec/changes/m9-lvs-simulation design.md D3, D4,
// "Area contracts"; capability simulation-command, and the delegated
// options of simulation-sweeps, simulation-corners and
// simulation-monte-carlo). Everything simulation-related goes through this
// one command: testbench editing, running jobs, results, run sets and the
// engine.
//
// State lives in editor::EditorState::sim (sim::Session): the testbenches
// (each change is saved to `simulations/<testbench>/testbench.json` and is
// one native undo step, layout-undo "Native undo events for Hefesto compound
// operations"), the job manager (configured on first use with
// make_worker_engine over the session's platform::WorkerHost), the run sets
// and the result store. Without an editor the command fails with
// CMD-USAGE-001 (cmd::require_editor).
//
// Owner: SIMCMD (M9 R4, task 14.1).

#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/engine/job.hpp"

namespace hefesto::cmd {
class CommandContext;
}

namespace hefesto::sim {

struct Session;
class JobManager;
struct ResultStore;
struct PreparedDeck;

/// Crafted-input limits of the command (standing rule of 2026-11-25, both
/// compat modes): a numeric word longer than this is `sim: bad number`
/// (SIM-CMD-004) ...
inline constexpr std::size_t kMaxNumberChars = 256;
/// ... and a list argument (comma list or script list) with more items is
/// refused with SIM-CMD-010 before anything is parsed or allocated.
inline constexpr std::size_t kMaxListItems = 100'000;

/// Adds `sim` to `registry`; false on a duplicate (CMD-REGISTRY-001).
[[nodiscard]] bool register_sim_command(cmd::CommandRegistry& registry);

/// The option names in the order of "Subcommand table" (`sim help`).
[[nodiscard]] const std::vector<std::string_view>& sim_option_names();

/// "Command and option matching": the option `word` selects (exact name
/// first, then a unique case-insensitive prefix); SIM-CMD-002 `sim:
/// ambiguous option "<w>"` or SIM-CMD-003 `sim: unknown option "<w>". Use
/// "sim help".`.
[[nodiscard]] diag::Outcome<std::string_view> match_sim_option(std::string_view word);

/// "Numeric argument syntax": a decimal or exponent float, an optional SPICE
/// scale suffix (t g meg k m u µ n p f, any case, `meg` before `m`), then
/// only unit letters; SIM-CMD-004 `sim: bad number "<w>"` otherwise.
[[nodiscard]] diag::Outcome<double> parse_sim_number(std::string_view word);

/// A list argument: comma-separated without spaces, or a script list
/// (space-separated words); every item a number of parse_sim_number.
[[nodiscard]] diag::Outcome<std::vector<double>> parse_sim_list(std::string_view word);

/// "Headless and batch use": polls the session's jobs until none is queued
/// or running (or `timeout` passes, when set). Returns true when any job of
/// the session ended `failed`. hefesto-cli calls it when a script ends and
/// exits non-zero on true.
[[nodiscard]] bool wait_for_jobs(Session& session, std::optional<std::chrono::milliseconds> timeout = std::nullopt);

/// Added in M9 R7 (SIMCORE): the session's job manager, set up on first use
/// over the session's platform::WorkerHost (make_worker_engine, the PDK
/// roots as read-only roots, the pool of this host); a host that cannot
/// start workers leaves Session::engine `unavailable`. Every `sim` call and
/// `schematic simulate` share it.
[[nodiscard]] JobManager& job_manager(cmd::CommandContext& ctx, Session& session);

/// Added in M9 R7 (SIMCORE): the session's result store, rooted at `sim/` of
/// the project on first use.
[[nodiscard]] ResultStore& result_store(cmd::CommandContext& ctx, Session& session);

/// Added in M9 R7 (SIMCORE): stores the files of a final job `id` under
/// `<result root>/<id>/` (simulation-analyses-and-results "Result storage"):
/// `deck.spice` (the deck's lines, each followed by a newline), `log.txt`
/// (`O `/`E ` lines), `job.json` and, when the job has vectors,
/// `result.raw`. A write that fails is the warning SIM-CMD-015, emitted on
/// `ctx`. Returns the `result.raw` written, or an empty path (no vectors, an
/// unknown job, or a failed write).
platform::Path store_job(cmd::CommandContext& ctx, Session& session, const JobId& id, const PreparedDeck& deck);

}  // namespace hefesto::sim

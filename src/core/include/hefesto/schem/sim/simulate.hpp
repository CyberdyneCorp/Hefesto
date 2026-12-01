// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `schematic simulate` (capability schematic-command, row `simulate`;
// capability schematic-simulation-integration "Schematic circuit source"):
// the active testbench schematic runs as a `schematic <file>` source. Its
// deck (schem::build_deck, built by the caller in the session's netlist
// environment) goes through sim::prepare's raw path and becomes a job of the
// editor's sim::Session job manager (sim::JobManager::submit, read-only use
// of the public sim/engine and sim/result APIs).
//
// With `wait` the call polls until the job ends, stores its results as `sim
// run -wait` does (`sim/<job>/log.txt`, `deck.spice`, `result.raw`) and
// fails with SCHEM-SIM-005 when the job did not complete; without it the job
// is queued and the front end (or `sim::wait_for_jobs`) polls it.
//
// The job manager is set up on first use as the `sim` command sets it up
// (a WorkerEngine over the session's platform::WorkerHost, the PDK store
// roots readable); this duplicates sim/cmd's Call::jobs() until SIMCMD
// exposes it (open item of M9 R5).
//
// Added in M9 R5 (SCHEMSIM, task 16.1). Owner: SCHEMSIM.

#pragma once

#include <string>

#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/schem/file/document.hpp"
#include "hefesto/schem/sim/deck.hpp"
#include "hefesto/sim/session.hpp"

namespace hefesto::schem {

struct SimulateRequest {
  bool wait = false;
  std::string corner;  // the job's corner label; empty: `default`
  std::string pdk;     // the active PDK (recorded in the testbench)
};

/// The job manager of `session`, set up over the context's worker host on
/// first use (the `sim` command's setup).
[[nodiscard]] sim::JobManager& session_jobs(cmd::CommandContext& ctx, sim::Session& session);

/// Runs `deck`, built from `testbench`, as a job; returns its id.
[[nodiscard]] diag::Outcome<sim::JobId> simulate(cmd::CommandContext& ctx, const Document& testbench,
                                                 const Deck& deck, const SimulateRequest& request);

/// Where the stored result of job `id` is: `<root>/<id>/result.raw` under
/// the session's result store root (`sim` when unset). Fix pass (review of
/// PR #155): the root was hard-coded to `sim`, so a store rooted elsewhere
/// was never read.
[[nodiscard]] platform::Path stored_result_path(const sim::Session& session, const sim::JobId& id);

}  // namespace hefesto::schem

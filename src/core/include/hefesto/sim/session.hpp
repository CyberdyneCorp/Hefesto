// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::Session: the simulation state of one session,
// editor::EditorState::sim (openspec/changes/m9-lvs-simulation design.md D4).
//
// Owner: SCAFFOLD owns the struct; each member belongs to the named
// workstream.

#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/sim/deck/deck.hpp"
#include "hefesto/sim/engine/job.hpp"
#include "hefesto/sim/engine/job_manager.hpp"
#include "hefesto/sim/result/result_store.hpp"
#include "hefesto/sim/runset/runset.hpp"

namespace hefesto::sim {

/// Whether a worker can start (the Simulate button's state, design D23).
enum class EngineStatus : std::uint8_t { unknown, available, unavailable };

struct Session {
  // SIMDECK / SIMCMD: the project's testbenches, in creation order.
  std::vector<Testbench> testbenches;

  // SIMENG: the job queue and the worker channels.
  JobManager jobs;

  // SIMADV: the run sets of this session.
  std::vector<RunSet> run_sets;

  // SIMRES: the result store and its index (the stored jobs, oldest first).
  ResultStore results;
  std::vector<JobId> stored_jobs;
  /// M9 R7 fix pass: the prepared deck of each submitted job whose files
  /// are not stored yet; store_finished_jobs (sim/cmd/commands.hpp) stores
  /// a job when it reaches a final state, with or without `-wait`.
  std::map<JobId, PreparedDeck> unstored;
  /// Q-SIM-40: the `result.raw` each kept job writes while it runs, until
  /// the job is stored (keep_for_store, store_job).
  std::map<JobId, std::shared_ptr<RawStream>> raw_streams;

  // SIMENG: the engine status and, when unavailable, the reason shown in
  // `simulation engine unavailable: <reason>`.
  EngineStatus engine = EngineStatus::unknown;
  std::string engine_reason;

  // SIMENG (M9 R10, sim-bench): live waveform viewers subscribed
  // (subscribe_live_data, sim/cmd/commands.hpp). Workers started while
  // there is none run without ngspice's per-point data callback.
  std::shared_ptr<std::atomic<std::uint32_t>> live_subscribers = std::make_shared<std::atomic<std::uint32_t>>(0);
  /// The subscription changed while a job was active: the engines are
  /// replaced at the next job_manager() call that finds none active.
  bool live_reset_pending = false;
};

}  // namespace hefesto::sim

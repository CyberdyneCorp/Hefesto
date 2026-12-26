// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::Engine: the simulation engine interface (openspec/changes/
// m9-lvs-simulation design.md D2, D9, "Area contracts" SIMENG; capability
// simulation-engine-embedding "Engine adapter boundary", "Callback
// contract", "Crash containment on desktop").
//
// The core never links ngspice. On desktop the engine runs in the
// `hefesto-simd` worker, which loads the `hefesto-ngspice-adapter` plugin
// (Q-SIM-20, Q-SIM-26); WorkerEngine talks to it over platform::WorkerHost
// (platform/worker_host.hpp, PLATFORM) with the frames of
// sim/engine/frames.hpp (SIMD). The in-process engine exists only in
// developer builds and loads the same plugin behind this interface
// (Q-SIM-22). scripts/check_engine_boundary.py enforces both rules.
//
// Owner: SIMENG.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::platform {
class WorkerHost;  // platform/worker_host.hpp (PLATFORM, task 5.3)
}

namespace hefesto::sim {

enum class EngineState : std::uint8_t { idle, loaded, running, paused, failed };

/// One result vector, copied into Hefesto-owned storage.
struct Vector {
  std::string name;
  std::string type;  // ngspice's vector type name, e.g. "voltage", "time"
  bool complex = false;
  std::vector<double> real;
  std::vector<double> imag;  // empty unless `complex`
  /// Added in M9 R13: the engine's name of the vector's plot (`op1`,
  /// `tran2`; ngspice numbers them across its session); empty when the
  /// source does not say (a raw import, a test engine). The final vectors of
  /// a run hold every plot it created, oldest first, each plot's vectors
  /// together ("Final vector retrieval").
  std::string plot{};
};

/// Called on the engine's reader thread; each callback copies what it keeps
/// and never blocks (Q-SIM-15).
struct EngineCallbacks {
  std::function<void(std::string_view line)> on_output;
  /// Error-stream lines (ngspice's `stderr ` prefix already removed). When
  /// unset, they go to on_output like any other job-log line.
  std::function<void(std::string_view line)> on_error;
  std::function<void(std::string_view status, double point)> on_progress;
  std::function<void(EngineState state)> on_state;
  /// Added in M9 R2: one streamed point of a vector (ngspice's SendData),
  /// for live display and progress only; stored results come from
  /// vectors() ("Final vector retrieval"). Unset: the stream is not sent.
  std::function<void(std::string_view vector, double value)> on_data;
  /// Added in M9 R11 (VIEWS): the worker voided the vectors it streamed
  /// since the last complete set (protocol 2 `vectors_reset`: the run's plot
  /// is not the one streamed). The job manager voids the job's live points.
  std::function<void()> on_vectors_reset;
  /// Added for Q-SIM-40: while a run lasts, the vectors received so far
  /// (borrowed for the call; only this callback's thread changes them)
  /// once every one of them holds `points` points, at most once per round
  /// of vectors the worker sends (Q-SIM-33), with the fraction of the run
  /// done (0 when unknown). `points` 0: a new set of vectors starts, and
  /// what earlier calls showed is void. It may write a file; the final
  /// vectors still come from vectors(). Unset: not called.
  std::function<void(std::span<const Vector> vectors, std::size_t points, double fraction)> on_points;
};

/// Added in M9 R2: what a load sends before the deck ("Deterministic engine
/// initialisation", "PDK initialisation commands"): the descriptor's
/// initialisation commands in order, then `setseed <seed>`.
struct LoadOptions {
  std::vector<std::string> init_commands;
  std::uint32_t seed = 1;
};

class Engine {
 public:
  virtual ~Engine() = default;

  virtual void set_callbacks(EngineCallbacks callbacks) = 0;
  /// M9 R2: the options are a second parameter (previously the worker
  /// client sent `setseed 1` and no initialisation commands).
  [[nodiscard]] virtual diag::Status load(const std::vector<std::string>& deck, const LoadOptions& options) = 0;
  /// The default options: no initialisation commands, seed 1.
  [[nodiscard]] diag::Status load(const std::vector<std::string>& deck) { return load(deck, LoadOptions{}); }
  [[nodiscard]] virtual diag::Status run() = 0;
  [[nodiscard]] virtual diag::Status pause() = 0;
  [[nodiscard]] virtual diag::Status resume() = 0;
  [[nodiscard]] virtual diag::Status cancel() = 0;
  /// The final vectors of the current plot.
  [[nodiscard]] virtual diag::Outcome<std::vector<Vector>> vectors() const = 0;
  /// Added in M9 R10: the final vectors handed over without a copy; the
  /// engine keeps none of them afterwards (a later vectors() returns an
  /// empty list). The default copies vectors().
  [[nodiscard]] virtual diag::Outcome<std::vector<Vector>> take_vectors() { return vectors(); }
  /// Added in M9 R10 (sim-bench): starts ending the engine without waiting
  /// for it, so several engines (and their owner's own clean-up) end at the
  /// same time; the destructor still waits. Only the destructor may follow.
  /// The default does nothing.
  virtual void begin_close() {}
  /// Added in M9 R15 (row R15-SIM-2, `sim engine kill`): kills the engine's
  /// worker process (SIGKILL on desktop) and waits until its exit is seen,
  /// so the engine is faulted as after a crash; returns that fault. The
  /// default (an engine without a worker process: the in-process engine)
  /// refuses with SIM-ENGINE-041 and stays usable.
  [[nodiscard]] virtual diag::Status kill_worker();
};

/// Added in M9 R10 (sim-bench, PR #190): the worker's only environment
/// variable, GLIBC_TUNABLES with this value. A 1 000-node transient keeps
/// ~40 MB of vectors in ngspice's memory, allocated ~80 KiB at a time on
/// ngspice's background thread; with 4 KiB pages that is ~10 000 page faults
/// and a TLB entry per vector page at every time point. One malloc arena
/// (`arena_max=1`: the background thread allocates from the main heap), a
/// 64 MiB top pad (the heap grows in large steps) and `hugetlb=1` (glibc
/// marks each step MADV_HUGEPAGE) put those vectors on transparent huge
/// pages where the kernel offers them. Only glibc reads it; other C
/// libraries, macOS included, ignore it. It changes allocation only, never
/// a result (simulation-engine-embedding: results do not depend on the
/// environment).
inline constexpr std::string_view kWorkerMallocTunables =
    "glibc.malloc.hugetlb=1:glibc.malloc.arena_max=1:glibc.malloc.top_pad=67108864";

/// How to start the worker (passed to WorkerHost as a WorkerSpec).
struct WorkerEngineOptions {
  std::string program = "hefesto-simd";
  std::string job_dir;                      // the only writable directory (design D9)
  std::vector<std::string> readonly_roots;  // the PDK store and the installed libraries
  /// Added in M9 R10 (sim-bench): false starts the worker with
  /// --no-live-data: ngspice gets no per-point data callback and
  /// EngineCallbacks::on_data is never called (no live viewer; the final
  /// vectors, progress statuses and stored results are unchanged).
  bool live_data = true;
};

/// A WorkerEngine over `host` (not owned; it outlives the engine); fails
/// when `host` is nullptr or cannot start a worker.
[[nodiscard]] diag::Outcome<std::unique_ptr<Engine>> make_worker_engine(platform::WorkerHost* host,
                                                                        const WorkerEngineOptions& options);

}  // namespace hefesto::sim

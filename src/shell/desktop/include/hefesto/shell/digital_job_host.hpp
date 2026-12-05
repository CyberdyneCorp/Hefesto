// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop host of the digital-flow jobs (openspec/changes/m10-digital-flow
// task 7.2, design D13): import planning, hashing, block loading and supply
// checks run off the UI thread with a cancel token and progress; what
// changes the layout (commit_import, set_representation) stays on the UI
// thread and is not a job.
//
// Unlike PlotRouteJobHost (whose jobs are Tcl commands that must run on the
// interpreter's thread), a digital job is a pure step: the work runs on a
// worker thread and never touches Raven, the interpreter or the layout
// database. The UI thread calls poll() once per frame: it delivers the
// latest progress (coalesced: a frame shows the newest) and, once the work
// returned, the end callback, both on the UI thread. request_cancel() sets
// the token the work polls (the core's plan_import polls it between files);
// the end callback then reports `cancelled`.
//
// One job at a time per host. The destructor cancels and joins the worker;
// callbacks are not called after it.
//
// Toolkit-free and unit-tested (tests/unit/digital/shell/digital_job_host_test.cpp).
// Owner: SHELL (openspec/changes/m10-digital-flow/design.md D3).

#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/shell/digital_block_service.hpp"

namespace hefesto::shell::digital {

/// What a running job shows (the Import Block progress card).
struct DigitalJobState {
  std::string label;  // "Importing spm"
  Progress progress;
  std::chrono::steady_clock::duration elapsed{};
  bool cancel_requested = false;
};

/// The card text "hashing spef/nom_*/spm.nom.spef · 4 of 7 files"; the step
/// alone when the total is unknown (indeterminate).
[[nodiscard]] std::string progress_text(const Progress& progress);

/// The bar's fraction in [0, 1]; nullopt when indeterminate.
[[nodiscard]] std::optional<double> progress_fraction(const Progress& progress);

class DigitalJobHost {
 public:
  /// Runs on the worker: report progress through `progress`, poll `cancel`.
  using Work = std::function<void(const ProgressSink& progress, const std::atomic<bool>& cancel)>;
  using OnProgress = std::function<void(const Progress&)>;
  using OnEnd = std::function<void(bool cancelled)>;

  DigitalJobHost();
  ~DigitalJobHost();
  DigitalJobHost(const DigitalJobHost&) = delete;
  DigitalJobHost& operator=(const DigitalJobHost&) = delete;

  /// Starts `work` on a worker thread; false (nothing started) when a job runs.
  bool start(std::string_view label, Work work, OnProgress on_progress, OnEnd on_end);
  /// UI thread, once per frame: delivers new progress, then the end.
  void poll();
  /// Cancel: true when a job runs (its token is set).
  bool request_cancel() noexcept;

  [[nodiscard]] bool busy() const noexcept;
  [[nodiscard]] std::optional<DigitalJobState> state() const;

  /// Blocks until the running job's work returned, then polls (tests and
  /// window close).
  void wait();

 private:
  struct Shared;
  std::shared_ptr<Shared> shared_;
};

}  // namespace hefesto::shell::digital

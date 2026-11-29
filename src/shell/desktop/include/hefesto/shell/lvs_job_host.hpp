// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop host of LVS runs (capability lvs-command "Execution model";
// openspec/changes/m9-lvs-simulation design D10, D23 "Progress and cancel
// reuse the M5 panel"; tasks.md 12.2, 17.2). It is the lvs::RunHost the
// window puts into lvs::Session::host, and reuses the M5 pattern of
// shell::MaskJobHost:
//
//   - `lvs` hands its run to the session's background task executor
//     (lvs::run_job); the command thread waits for it and calls the pump
//     about every interval, where the window draws a frame and takes the
//     Interrupt input (the window holds a ScriptInputBlock while it draws,
//     so no command runs meanwhile; the layout database stays read-only);
//   - the worker reports `<k>/<n> <cell1> vs <cell2>` for each pair; the
//     canvas Interrupt card shows it after kLongRunning ("LVS a.spice ·
//     14 s", "3/7 inv vs inv");
//   - console lines typed while it runs wait as behind a script
//     (TclConsoleSession::set_external_busy answers busy());
//   - request_cancel() (the Interrupt card, Ctrl-C) sets the session's
//     cancel flag; the run ends after its current pair as `LVS cancelled`.
//
// Toolkit-free and unit-tested; the worker never touches Raven.
//
// Owner: SHELL (LVSFLOW, M9 R4).

#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/lvs/cmd/run_host.hpp"
#include "hefesto/shell/script_consent_model.hpp"

namespace hefesto::shell {

/// What a running LVS job shows.
struct LvsJobState {
  std::string document;  // the run's document ("a.spice", a layout cell)
  std::string progress;  // the last `<k>/<n> <cell1> vs <cell2>`, empty before the first pair
  std::chrono::steady_clock::duration elapsed{};
  bool cancel_requested = false;
};

/// The Interrupt card of a run that took kLongRunning: "LVS a.spice · 14 s"
/// with the pair in progress, or "Stopping after the current pair" after
/// Interrupt; nullopt before.
[[nodiscard]] std::optional<InterruptCardView> lvs_job_card(const LvsJobState& state);

class LvsJobHost final : public lvs::RunHost {
 public:
  using OnEnd = std::function<void(std::string_view document, const lvs::LvsResult& result)>;

  LvsJobHost() = default;

  /// Called on the command thread about every `interval` while a run waits.
  void set_pump(std::function<void()> pump, std::chrono::milliseconds interval = std::chrono::milliseconds{50});
  /// Called on the command thread when a run ended (the window refreshes
  /// the chip).
  void set_on_end(OnEnd on_end) { on_end_ = std::move(on_end); }

  [[nodiscard]] bool busy() const noexcept { return busy_.load(std::memory_order_acquire); }
  /// The running job, or nullopt.
  [[nodiscard]] std::optional<LvsJobState> state() const;
  /// Interrupt: true when a run is in progress (its cancel flag is set).
  bool request_cancel() noexcept;

  // lvs::RunHost
  void run_started(std::string_view document, std::shared_ptr<std::atomic<bool>> cancel) override;
  void run_progress(const std::string& text) override;
  void run_waiting() override;
  [[nodiscard]] std::chrono::milliseconds wait_interval() const override { return interval_; }
  void run_ended(std::string_view document, const lvs::LvsResult& result) override;

 private:
  mutable std::mutex mutex_;  // document_, progress_, started_, cancel_
  std::string document_;
  std::string progress_;
  std::chrono::steady_clock::time_point started_{};
  std::shared_ptr<std::atomic<bool>> cancel_;
  std::atomic<bool> busy_{false};
  std::atomic<bool> cancel_requested_{false};
  std::function<void()> pump_;
  std::chrono::milliseconds interval_{50};
  OnEnd on_end_;
};

}  // namespace hefesto::shell

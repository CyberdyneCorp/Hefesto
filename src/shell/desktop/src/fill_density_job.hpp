// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Fill & Density panel's long operation (openspec/changes/
// m13-tapeout-fill design.md D13, D14, task 10.2; capability
// tapeout-fill-and-density "In-process execution on every platform"). The
// panel never calls the generator: a run is one `fillgen` or `density`
// command line posted to the command queue, which echoes it and runs it
// through the session's job host (MaskJobHost, whose progress and Cancel
// this shows). One run at a time; a second start is refused while one is
// queued or running.
//
// Toolkit-free; unit-tested headless
// (tests/unit/shell/fill_density_model_test.cpp).
//
// Owner: SHELL (m13-tapeout-fill design.md D3).

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace hefesto::shell {

enum class FillJobKind : std::uint8_t { fill, density, clear };

/// How a posted command ended.
struct FillJobOutcome {
  bool ok = false;
  std::string result;  // "pass" or "fail" of a successful run
  std::string error;   // "<code>: <text>" of a failed one
};

/// The shell services a run needs.
struct FillJobPorts {
  /// Posts one command line to the command queue; `done` is called once, on
  /// the UI thread, when it ended.
  std::function<void(const std::string& line, std::function<void(FillJobOutcome)> done)> post;
  /// The running job's fraction in [0, 1], when it reported one.
  std::function<std::optional<double>()> fraction;
  /// Asks the running job to stop (the Interrupt card's flag).
  std::function<void()> cancel;
};

/// What the running card shows.
struct FillJobCard {
  std::string title;                 // "Generating fill", "Checking density"
  std::optional<int> percent;        // rounded down
  bool cancel_enabled = true;        // false once Cancel was pressed
  std::string note;                  // after Cancel: what is left unchanged
};

class FillDensityJob {
 public:
  explicit FillDensityJob(FillJobPorts ports);

  /// Posts `line`; false when a run is active or the line is empty.
  /// `finished` is called once with the outcome, after active() is false.
  bool start(FillJobKind kind, const std::string& line, std::function<void(const FillJobOutcome&)> finished);
  /// Cancel: true when a run was active and not cancelled yet.
  bool cancel();
  [[nodiscard]] bool active() const noexcept { return state_->active; }
  /// The running card, or nullopt.
  [[nodiscard]] std::optional<FillJobCard> card() const;
  /// The last finished run's outcome.
  [[nodiscard]] const std::optional<FillJobOutcome>& last() const noexcept { return state_->last; }

 private:
  /// Shared with the posted callback, which may outlive a closed panel.
  struct State {
    bool active = false;
    bool cancelled = false;
    FillJobKind kind = FillJobKind::fill;
    std::optional<FillJobOutcome> last;
  };

  FillJobPorts ports_;
  std::shared_ptr<State> state_;
};

}  // namespace hefesto::shell

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scripted ports for tests (openspec/changes/m13-tapeout-shuttle/design.md
// D4): each returns what the test gave it and records how it was called, so
// assembly, export and readiness can be tested without the parallel
// changes.
//
// Owner: SCAFFOLD.

#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/shuttle/ports/fill_port.hpp"
#include "hefesto/tapeout/shuttle/ports/sealring_port.hpp"
#include "hefesto/tapeout/shuttle/ports/signoff_port.hpp"

namespace hefesto::tapeout::shuttle {

/// Returns the given summary, or the given error, from every run.
class ScriptedSignoffPort final : public SignoffPort {
 public:
  explicit ScriptedSignoffPort(SignoffSummary summary) : summary_(std::move(summary)) {}
  explicit ScriptedSignoffPort(diag::Diagnostic error) : error_(std::move(error)) {}

  [[nodiscard]] diag::Outcome<SignoffSummary> run(const SignoffRequest& request, const CancelToken& cancel) override;

  [[nodiscard]] int calls() const noexcept { return calls_; }
  /// The request of the last run; nullopt before the first.
  [[nodiscard]] const std::optional<SignoffRequest>& last_request() const noexcept { return last_; }

 private:
  SignoffSummary summary_;
  std::optional<diag::Diagnostic> error_;
  std::optional<SignoffRequest> last_;
  int calls_ = 0;
};

/// Available or not as given; `place` succeeds, or returns the given error.
class ScriptedSealRingPort final : public SealRingPort {
 public:
  explicit ScriptedSealRingPort(bool available, std::optional<diag::Diagnostic> error = std::nullopt)
      : available_(available), error_(std::move(error)) {}

  [[nodiscard]] bool available() const override { return available_; }
  [[nodiscard]] diag::Outcome<diag::Done> place(db::CellDef& top, const ProgramProfile& profile,
                                                const Slot& slot) override;

  /// The slot names `place` was called with, in order.
  [[nodiscard]] const std::vector<std::string>& placed_slots() const noexcept { return slots_; }

 private:
  bool available_;
  std::optional<diag::Diagnostic> error_;
  std::vector<std::string> slots_;
};

/// Available or not as given; `ensure` returns the given state, or the
/// given error.
class ScriptedFillPort final : public FillPort {
 public:
  explicit ScriptedFillPort(bool available, FillState state = FillState::fresh,
                            std::optional<diag::Diagnostic> error = std::nullopt)
      : available_(available), state_(state), error_(std::move(error)) {}

  [[nodiscard]] bool available() const override { return available_; }
  [[nodiscard]] diag::Outcome<FillState> ensure(db::CellDef& top, const ProgramProfile& profile) override;

  [[nodiscard]] int calls() const noexcept { return calls_; }

 private:
  bool available_;
  FillState state_;
  std::optional<diag::Diagnostic> error_;
  int calls_ = 0;
};

}  // namespace hefesto::tapeout::shuttle

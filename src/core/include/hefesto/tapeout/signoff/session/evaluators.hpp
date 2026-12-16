// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The engine items as run evaluators (capability tapeout-signoff-checklist
// "Magic DRC sign-off run", "Antenna check item", "Sign-off run isolation
// and execution"; design D7, Q-TAPEOUT-57).
//
// SessionCache opens one sign-off session per run, on first use, for the
// items that read the input back (Magic DRC, antenna, LVS, pins), with
// RunContext::services and RunContext::magic_compat, and loads the run's
// top cell in it. Without services, or without a top cell, those items are
// `not-run` (TAPEOUT-SIGNOFF-252).
//
// add_engine_evaluators registers `magic-drc` (with the unread-input-layer
// finding of Q-TAPEOUT-59 and the text report `magic_drc.txt` as evidence)
// and `antenna`.
//
// Owner: ENGINE.

#pragma once

#include <memory>
#include <optional>
#include <string>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/tapeout/signoff/session/session.hpp"

namespace hefesto::tapeout::signoff {

class SessionCache {
 public:
  /// The session of `item`'s run with its top cell loaded, or why not.
  [[nodiscard]] diag::Outcome<SignoffSession*> get(ItemContext& item);

 private:
  std::string run_id_;
  std::optional<diag::Outcome<std::unique_ptr<SignoffSession>>> session_;
};

/// The outcome of an item that could not get its session.
[[nodiscard]] ItemOutcome session_unavailable(const diag::Diagnostic& why);

void add_engine_evaluators(RunContext& context, std::shared_ptr<SessionCache> sessions);

}  // namespace hefesto::tapeout::signoff

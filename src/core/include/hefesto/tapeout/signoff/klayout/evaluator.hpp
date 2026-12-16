// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// KLayout deck items as run evaluators, and attaching a report produced
// elsewhere (capability tapeout-signoff-checklist "Position on KLayout DRC
// decks", "KLayout deck invocation and report import"; design D8,
// Q-TAPEOUT-61, -62).
//
// A deck item runs through RunContext::tool_runner:
// - no runner, or one that is not supported: `not-run` with the message
//   that the check needs a desktop with KLayout (TAPEOUT-SIGNOFF-301);
// - `klayout -v` once per run (failure: the same `not-run`); its text is
//   the `klayout` fingerprint entry;
// - the deck in `signoff/<run-id>/klayout/<deck>/` (logs kept there);
//   timeout or cancel: `not-run` (304/305); a non-zero exit, a missing
//   report or a failed start: `fail` with the log tail (306/307/314);
// - the `.lyrdb` imported (pass or fail; informational categories do not
//   fail), the sidecar written beside it, evidence and fingerprint
//   (deck, `file:deck`, `rd:<name>`, `klayout`) recorded.
//
// attach_report applies an attached `.lyrdb` to a deck item of a run when
// match_attached accepts it (the item then carries the match text,
// TAPEOUT-SIGNOFF-315); a refusal leaves the item unchanged (316).
//
// Owner: KLAYOUT.

#pragma once

#include <chrono>
#include <string>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/klayout/klayout.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"

namespace hefesto::tapeout::signoff {

/// The settings of D8 (`signoff.klayout_path`, `signoff.klayout_timeout_s`).
struct KlayoutSettings {
  std::string executable = "klayout";
  std::chrono::seconds timeout{4 * 60 * 60};
};

/// The text of the "needs a desktop with KLayout" note.
inline constexpr std::string_view kNeedsKlayoutText =
    "not run: this check needs a desktop with KLayout; it runs on desktop or in the program's CI";

void add_klayout_evaluator(RunContext& context, const KlayoutSettings& settings = {});

/// Applies the report at `report_path` to deck item `item_id` of `run`.
/// Fails (TAPEOUT-SIGNOFF-316) when the report is refused or the item is
/// not a deck item of the run.
[[nodiscard]] diag::Outcome<AttachDecision> attach_report(platform::FileSystem& files, RunResult& run,
                                                          const ChecklistProfile& profile, std::string_view item_id,
                                                          const platform::Path& report_path);

}  // namespace hefesto::tapeout::signoff

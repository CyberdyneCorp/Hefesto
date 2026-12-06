// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Magic DRC item and its text report (capability
// tapeout-signoff-checklist "Magic DRC sign-off run"; openspec/changes/
// m13-tapeout-signoff/design.md D7).
//
// collect_magic_drc runs, in the session (top loaded by load_top): `drc
// style drc(full)` (a technology without that style keeps its current one
// and the item notes it, TAPEOUT-SIGNOFF-256, Q-TAPEOUT-192), `drc
// euclidean on`, the forced recheck of the whole top cell, the checker
// until it is idle (polling `cancel` between squares; a cancel is
// TAPEOUT-SIGNOFF-255), then the `drc listall why` groups. run_magic_drc
// turns them into the item: `pass` when the count is 0, else `fail` on a
// blocking item and `warning` on a warning item (the wafer.space
// non-gating case), one marker per error box in database units of the
// input (internal units x output scale x 1000), and the message
// `[INFO]: COUNT: <n>`. format_magic_drc_report writes tt's
// `magic_drc.tcl` report byte for byte.
//
// Owner: ENGINE.

#pragma once

#include <atomic>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/cmd/value.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"

namespace hefesto::tapeout::signoff {

class SignoffSession;  // session/session.hpp

/// One `drc listall why` entry: the why text and its error boxes
/// (lower-left, upper-right) in internal units.
struct DrcWhy {
  std::string why;
  std::vector<std::pair<Point, Point>> boxes;
  friend bool operator==(const DrcWhy&, const DrcWhy&) = default;
};
using DrcWhyList = std::vector<DrcWhy>;

/// The Magic DRC run of the session's loaded top, with its notes.
struct MagicDrcRun {
  DrcWhyList errors;
  std::vector<Message> notes;
  double scale = 1.0;  // microns per internal unit
};

/// The groups of a `drc listall why` result ({text {{x1 y1 x2 y2} ...}} ...).
[[nodiscard]] DrcWhyList why_list(const cmd::Value& listall);

[[nodiscard]] diag::Outcome<MagicDrcRun> collect_magic_drc(SignoffSession& session, const std::atomic<bool>& cancel);

/// The item of `run` under `spec` (result, markers, count message).
[[nodiscard]] ProviderOutcome magic_drc_outcome(const MagicDrcRun& run, const ItemSpec& spec, std::string_view top);

[[nodiscard]] ProviderOutcome run_magic_drc(SignoffSession& session, const ItemSpec& spec,
                                            const std::atomic<bool>& cancel);

/// The tt `magic_drc.tcl` text report of `errors` with output `scale`.
[[nodiscard]] diag::Status format_magic_drc_report(std::string_view top, const DrcWhyList& errors, double scale,
                                                   std::ostream& out);

/// The result of a failing item: `warning` when its severity is warning.
[[nodiscard]] Result failure_result(const ItemSpec& spec) noexcept;

}  // namespace hefesto::tapeout::signoff

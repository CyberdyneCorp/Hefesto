// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Magic DRC item and its text report (capability
// tapeout-signoff-checklist "Magic DRC sign-off run"; openspec/changes/
// m13-tapeout-signoff/design.md D7). Area contract published by the
// round-1 scaffold; run_magic_drc answers not-run with CORE-NOTIMPL-011 and
// format_magic_drc_report writes nothing until ENGINE (round 2).
//
// Owner: ENGINE (scaffold stubs: SCAFFOLD).

#pragma once

#include <atomic>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
};
using DrcWhyList = std::vector<DrcWhy>;

[[nodiscard]] ProviderOutcome run_magic_drc(SignoffSession& session, const ItemSpec& spec,
                                            const std::atomic<bool>& cancel);

/// The tt `magic_drc.tcl` text report of `errors` with output `scale`.
[[nodiscard]] diag::Status format_magic_drc_report(std::string_view top, const DrcWhyList& errors, double scale,
                                                   std::ostream& out);

}  // namespace hefesto::tapeout::signoff

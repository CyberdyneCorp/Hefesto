// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The SignoffPort adapter onto the sign-off checklist of
// m13-tapeout-signoff (capability tapeout-shuttle-packages "Reproduced
// program prechecks", "Submission readiness summary";
// openspec/changes/m13-tapeout-shuttle/design.md D4, task 11.1;
// Q-TAPEOUT-27, -330, -331).
//
// ChecklistSignoffPort runs tapeout::signoff::run_signoff() with the
// default evaluator table on the written package GDS, read back from disk
// through the local file system (the package writer writes there), and
// maps the run back to the profile's checks:
// - the program profile becomes a checklist profile (to_checklist_profile):
//   pdk, slots, top, layers, requires and the checks, each check under its
//   checklist item id (checklist_item_id, Q-TAPEOUT-330);
// - each checklist item result becomes the check's result: pass, fail,
//   waived and not-run as such, `warning` and `not-applicable` as pass with
//   a message, `external` as external;
// - `ready` is the checklist's evaluate_ready() on a complete run.
// The run folder goes under SignoffRequest::report_base, never inside the
// package (Q-TAPEOUT-331). The signoff API is used read-only.
//
// Owner: INTEGRATION (m13-tapeout-shuttle design D3).

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "hefesto/tapeout/shuttle/ports/signoff_port.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"

namespace hefesto::platform {
struct PlatformServices;
}

namespace hefesto::tapeout::shuttle {

/// The checklist item id a program check runs as (Q-TAPEOUT-330): a check
/// with a KLayout deck runs as `klayout:<id>`; a check whose id is a
/// checklist item id keeps it; a check the table of program check ids maps
/// (`pin-check` -> `pins`, `check-size` -> `boundary`, ...) takes the
/// mapped id; any other check keeps its own id and the checklist reports it
/// `not-run` (no evaluator for that kind).
[[nodiscard]] std::string checklist_item_id(const CheckItem& check);

/// The checklist profile of a program profile (Q-TAPEOUT-27, -65): the
/// fields the checklist reads, the checks in the program's order under
/// their checklist item ids. A second check that maps to an id already
/// taken keeps its own id.
[[nodiscard]] signoff::ChecklistProfile to_checklist_profile(const ProgramProfile& profile);

struct ChecklistPortOptions {
  /// The session's services, for the items that open a sign-off session
  /// (Magic DRC, antenna, LVS); nullptr: those items are `not-run`. The run
  /// reads the package and writes its report folder through their file
  /// system; without services, through the local one.
  const platform::PlatformServices* services = nullptr;
  /// The root of the pinned PDK (`<root>/<variant>/libs.tech/...`); empty:
  /// the items that need PDK files are `not-run`.
  std::filesystem::path pdk_root;
  bool magic_compat = true;
};

class ChecklistSignoffPort final : public SignoffPort {
 public:
  explicit ChecklistSignoffPort(ChecklistPortOptions options = {});

  [[nodiscard]] diag::Outcome<SignoffSummary> run(const SignoffRequest& request, const CancelToken& cancel) override;

 private:
  ChecklistPortOptions options_;
};

}  // namespace hefesto::tapeout::shuttle

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SignoffPort: how shuttle export runs the sign-off checklist on the
// written package GDS (capability tapeout-shuttle-packages "Reproduced
// program prechecks", "Submission readiness summary";
// openspec/changes/m13-tapeout-shuttle/design.md D4; Q-TAPEOUT-25).
//
// The checklist is built in parallel by m13-tapeout-signoff. Until its API is
// on main, StubSignoffPort answers: every profile check `not-run`, never
// ready. INTEGRATION writes the real adapter in ports/ once the checklist
// lands; the parallel change implements its target in its own area.
//
// Owner: SCAFFOLD (port and stub); INTEGRATION (adapter).

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/ports/cancel.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

/// The result of one checklist item.
enum class CheckResult : std::uint8_t {
  pass,
  fail,
  waived,
  not_run,   // not evaluated in this run (or in this build)
  external,  // a repository-policy item the program's own precheck runs
};

/// The lower-case name shown in summaries: "pass", "fail", "waived",
/// "not-run", "external".
[[nodiscard]] std::string_view check_result_name(CheckResult result) noexcept;

/// What sign-off is asked to check: the package GDS as written and read
/// back from disk ("Final layout assembly"), never the in-memory layout.
/// Whether the written layout's fill cell matches the layout it fills
/// (fill staleness, Q-TAPEOUT-48), read in the exporting session: the
/// digest is a cell property and does not travel in the stream.
enum class FillFreshness : std::uint8_t { unknown, current, stale };

struct SignoffRequest {
  std::filesystem::path gds;   // the written package layout file
  std::string gds_sha256;      // its SHA-256 (hex), as in the manifest
  std::string pdk_pin;         // the project's PDK pin ("sky130A@<hash>")
  ProgramProfile profile;      // the profile whose `checks` are run, in order
  /// Where the checklist writes its run folder (round 3, additive;
  /// Q-TAPEOUT-331): `<project>/signoff`, or `<folder>.signoff` beside the
  /// package folder; never inside the package. Required by the checklist
  /// adapter, which has no shared default folder.
  std::filesystem::path report_base;
  /// The fill of the layout this export wrote; unknown for a kept file or a
  /// profile without fill (round 4, additive).
  FillFreshness fill = FillFreshness::unknown;
};

/// One checklist row, under the program's own check name.
struct SignoffItem {
  std::string id;            // CheckItem::id
  std::string program_name;  // CheckItem::program_name
  std::string title;
  CheckResult result = CheckResult::not_run;
  CheckSeverity severity = CheckSeverity::error;
  bool stale = false;  // computed against an older profile version or layout
  std::vector<std::string> messages;

  friend bool operator==(const SignoffItem&, const SignoffItem&) = default;
};

/// The checklist outcome for one package.
struct SignoffSummary {
  bool ready = false;
  /// Why the summary is not ready when no item says so (e.g. "sign-off
  /// checklist not available in this build"); empty otherwise.
  std::string reason;
  std::string profile_id;
  std::uint32_t profile_version = 0;
  std::vector<SignoffItem> items;  // in the profile's check order
  std::filesystem::path report_folder;
  std::vector<diag::Diagnostic> diagnostics;  // warnings of the run (e.g. TAPEOUT-SHUTTLE-003)
};

class SignoffPort {
 public:
  SignoffPort() = default;
  SignoffPort(const SignoffPort&) = delete;
  SignoffPort& operator=(const SignoffPort&) = delete;
  virtual ~SignoffPort() = default;

  /// Runs the profile's checks on `request.gds`. An error outcome means the
  /// checklist could not run at all; failing items are a summary.
  [[nodiscard]] virtual diag::Outcome<SignoffSummary> run(const SignoffRequest& request, const CancelToken& cancel) = 0;
};

/// The reason StubSignoffPort gives.
inline constexpr std::string_view kSignoffUnavailable = "sign-off checklist not available in this build";

/// A summary listing every check of `profile` as `not_run`, never ready,
/// with `reason` (used by the stub, and by the export when sign-off is
/// skipped).
[[nodiscard]] SignoffSummary not_run_summary(const ProgramProfile& profile, std::string_view reason);

/// The stub of Q-TAPEOUT-25: every profile check `not-run`, `ready =
/// false`, reason kSignoffUnavailable, one TAPEOUT-SHUTTLE-003 warning.
/// It can never make a package ready.
class StubSignoffPort final : public SignoffPort {
 public:
  [[nodiscard]] diag::Outcome<SignoffSummary> run(const SignoffRequest& request, const CancelToken& cancel) override;
};

}  // namespace hefesto::tapeout::shuttle

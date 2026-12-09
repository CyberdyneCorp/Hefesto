// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The readiness summary (design D8; Q-TAPEOUT-15, -25).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/validate/readiness.hpp"

#include <algorithm>
#include <utility>

#include "hefesto/tapeout/shuttle/package/validate/checks.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

bool is_klayout(const ProgramProfile& profile, const SignoffItem& item) {
  const auto it = std::find_if(profile.checks.begin(), profile.checks.end(),
                               [&item](const CheckItem& c) { return c.id == item.id; });
  return it != profile.checks.end() && it->klayout.has_value();
}

std::string blocking_text(const ProgramProfile& profile, const SignoffItem& item) {
  std::string text = item.program_name + " (" + std::string{check_result_name(item.result)} + ")";
  if (item.result == CheckResult::not_run && is_klayout(profile, item)) {
    text += ": the program's CI runs it after the push";
  }
  return text;
}

}  // namespace

diag::Outcome<Readiness> build_readiness(const ProgramProfile& profile, const ValidationReport& validation,
                                         const SignoffSummary& signoff, bool draft, bool written) {
  Readiness r;
  r.unverified = profile.verification.unverified;
  r.external_steps = profile.external_steps;
  r.verified_on = profile.verification.last_confirmed;
  for (const diag::Diagnostic& d : validation.messages) {
    if (d.severity == diag::Severity::error) {
      r.blocking.push_back(d.code + " " + d.text);
    }
  }
  for (const SignoffItem& item : signoff.items) {
    if (blocks_ready(item)) {
      r.blocking.push_back(blocking_text(profile, item));
    }
  }
  if (draft) {
    r.blocking.emplace_back("draft export: a required seal-ring or fill step did not run");
  }
  if (!signoff.ready && !signoff.reason.empty()) {
    r.blocking.push_back(signoff.reason);
  }
  r.ready = written && validation.clean() && signoff.ready && !draft;
  if (!written) {
    r.exit_status = kExitNothingWritten;
  } else {
    r.exit_status = r.ready ? kExitReady : kExitNotReady;
  }
  return r;
}

std::vector<std::string> summary_lines(const ProgramProfile& profile, const Readiness& readiness,
                                       const SignoffSummary& signoff, const std::filesystem::path& folder,
                                       std::string_view manifest_sha256) {
  std::vector<std::string> lines;
  lines.push_back("package: " + folder.string());
  lines.push_back("manifest sha256: " + (manifest_sha256.empty() ? std::string{"(none)"} : std::string{manifest_sha256}));
  lines.push_back("profile: " + profile.id + " version " + std::to_string(profile.version));
  lines.emplace_back(readiness.ready ? "ready: yes" : "ready: no, the package is not ready");
  for (const std::string& b : readiness.blocking) {
    lines.push_back("  blocking: " + b);
  }
  if (!signoff.reason.empty()) {
    lines.push_back("sign-off: " + signoff.reason);
  }
  lines.push_back("profile facts last confirmed: " + readiness.verified_on);
  for (const UnverifiedFact& fact : readiness.unverified) {
    lines.push_back("  unverified: " + fact.fact + " (check against " + fact.check_against + ")");
  }
  for (const std::string& step : readiness.external_steps) {
    lines.push_back("  next step: " + step);
  }
  return lines;
}

}  // namespace hefesto::tapeout::shuttle

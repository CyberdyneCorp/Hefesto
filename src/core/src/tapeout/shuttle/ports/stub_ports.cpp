// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The stub ports of Q-TAPEOUT-25 and Q-TAPEOUT-26
// (openspec/changes/m13-tapeout-shuttle/design.md D4): none can make a
// package ready.
//
// Owner: SCAFFOLD.

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/shuttle/codes.hpp"
#include "hefesto/tapeout/shuttle/ports/fill_port.hpp"
#include "hefesto/tapeout/shuttle/ports/sealring_port.hpp"
#include "hefesto/tapeout/shuttle/ports/shuttle_ports.hpp"
#include "hefesto/tapeout/shuttle/ports/signoff_port.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

// "<a>, <b>" or "(no pattern)".
std::string join_patterns(const std::vector<std::string>& patterns) {
  if (patterns.empty()) {
    return "(no pattern)";
  }
  std::string out;
  for (const auto& p : patterns) {
    out += out.empty() ? "" : ", ";
    out += p;
  }
  return out;
}

std::string unavailable_text(std::string_view step, const ProgramProfile& profile,
                             const std::vector<std::string>& patterns) {
  return std::string{step} + " required by " + profile.id + ": the " + std::string{step} +
         " generator is not available in this build and no cell matches " + join_patterns(patterns);
}

}  // namespace

std::string_view check_result_name(CheckResult result) noexcept {
  switch (result) {
    case CheckResult::pass:
      return "pass";
    case CheckResult::fail:
      return "fail";
    case CheckResult::waived:
      return "waived";
    case CheckResult::not_run:
      return "not-run";
    case CheckResult::external:
      return "external";
  }
  return "not-run";
}

SignoffSummary not_run_summary(const ProgramProfile& profile, std::string_view reason) {
  SignoffSummary summary;
  summary.ready = false;
  summary.reason = std::string{reason};
  summary.profile_id = profile.id;
  summary.profile_version = profile.version;
  summary.items.reserve(profile.checks.size());
  for (const auto& check : profile.checks) {
    SignoffItem item;
    item.id = check.id;
    item.program_name = check.program_name;
    item.title = check.program_name;
    item.result = CheckResult::not_run;
    item.severity = check.severity;
    summary.items.push_back(std::move(item));
  }
  return summary;
}

diag::Outcome<SignoffSummary> StubSignoffPort::run(const SignoffRequest& request, const CancelToken& /*cancel*/) {
  SignoffSummary summary = not_run_summary(request.profile, kSignoffUnavailable);
  summary.diagnostics.push_back(diag::make_native(codes::kSignoffUnavailable, std::string{kSignoffUnavailable}));
  return summary;
}

diag::Outcome<diag::Done> StubSealRingPort::place(db::CellDef& /*top*/, const ProgramProfile& profile,
                                                  const Slot& /*slot*/) {
  return diag::make_native(codes::kSealRingUnavailable,
                           unavailable_text("seal ring", profile, profile.requirements.seal_ring_cell));
}

diag::Outcome<FillState> StubFillPort::ensure(db::CellDef& /*top*/, const ProgramProfile& profile) {
  return diag::make_native(codes::kFillUnavailable, unavailable_text("fill", profile, profile.requirements.fill_cell));
}

ShuttlePorts stub_ports() {
  return ShuttlePorts{std::make_shared<StubSignoffPort>(), std::make_shared<StubSealRingPort>(),
                      std::make_shared<StubFillPort>()};
}

ShuttlePorts default_ports() {
  return stub_ports();
}

}  // namespace hefesto::tapeout::shuttle

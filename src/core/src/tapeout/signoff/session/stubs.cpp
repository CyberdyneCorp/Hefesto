// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of session/, drc/ and antenna/ (openspec/changes/
// m13-tapeout-signoff tasks.md 2.1): CORE-NOTIMPL-011 until ENGINE (tasks
// 9.1-9.3) replaces this file.
//
// Owner: ENGINE (scaffold stubs: SCAFFOLD).

#include "hefesto/tapeout/signoff/not_implemented.hpp"
#include "hefesto/tapeout/signoff/antenna/antenna.hpp"
#include "hefesto/tapeout/signoff/drc/magic_drc.hpp"
#include "hefesto/tapeout/signoff/session/session.hpp"

namespace hefesto::tapeout::signoff {

namespace {

ProviderOutcome not_run(std::string_view what) {
  const auto error = signoff::not_implemented(what);
  ProviderOutcome outcome;
  outcome.result = Result::not_run;
  outcome.messages.push_back(Message{error.code, error.text, std::nullopt});
  return outcome;
}

}  // namespace

diag::Outcome<std::unique_ptr<SignoffSession>> SignoffSession::open(const RunRequest& /*request*/,
                                                                    platform::PlatformServices /*services*/) {
  return signoff::not_implemented("signoff SignoffSession::open");
}

ProviderOutcome run_magic_drc(SignoffSession& /*session*/, const ItemSpec& /*spec*/,
                              const std::atomic<bool>& /*cancel*/) {
  return not_run("signoff run_magic_drc");
}

diag::Status format_magic_drc_report(std::string_view /*top*/, const DrcWhyList& /*errors*/, double /*scale*/,
                                     std::ostream& /*out*/) {
  return signoff::not_implemented("signoff format_magic_drc_report");
}

ProviderOutcome run_antenna(SignoffSession& /*session*/, const ItemSpec& /*spec*/,
                            const std::atomic<bool>& /*cancel*/) {
  return not_run("signoff run_antenna");
}

}  // namespace hefesto::tapeout::signoff

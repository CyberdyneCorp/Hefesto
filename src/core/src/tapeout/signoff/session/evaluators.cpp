// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The engine items as run evaluators (see
// hefesto/tapeout/signoff/session/evaluators.hpp; design D7, Q-TAPEOUT-57, -59).
//
// Owner: ENGINE.

#include "hefesto/tapeout/signoff/session/evaluators.hpp"

#include <sstream>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/signoff/antenna/antenna.hpp"
#include "hefesto/tapeout/signoff/drc/magic_drc.hpp"
#include "hefesto/tapeout/signoff/layers/evaluator.hpp"
#include "tapeout/signoff/session/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

ItemOutcome evaluate_magic_drc(ItemContext& item, SessionCache& sessions) {
  auto session = sessions.get(item);
  if (!session.ok()) {
    return session_unavailable(session.error());
  }
  auto run = collect_magic_drc(*session.value(), item.context.cancel);
  if (!run.ok()) {
    return session_unavailable(run.error());
  }
  ItemOutcome outcome = magic_drc_outcome(run.value(), item.spec, item.run.top);
  std::ostringstream report;
  (void)format_magic_drc_report(item.run.top, run.value().errors, run.value().scale, report);
  (void)item.context.files.create_directories(item.evidence_dir);
  const platform::Path path = item.evidence_dir / "magic_drc.txt";
  if (item.context.files.write_atomic(path, report.str()).ok()) {
    outcome.evidence.push_back((item.evidence_dir.filename() / "magic_drc.txt").generic_string());
  } else {
    outcome.messages.push_back(Message{std::string{session_codes::kReport},
                                       "cannot write " + path.generic_string(), std::nullopt});
  }
  ExportContext findings;
  findings.read_back = true;
  findings.unread_layers = session.value()->unread_layers();
  append_finding(outcome, export_findings(findings)[2]);
  return outcome;
}

ItemOutcome evaluate_antenna(ItemContext& item, SessionCache& sessions) {
  auto session = sessions.get(item);
  if (!session.ok()) {
    return session_unavailable(session.error());
  }
  (void)item.context.files.create_directories(item.evidence_dir);
  return run_antenna(*session.value(), item.spec, item.context.cancel, item.evidence_dir);
}

}  // namespace

diag::Outcome<SignoffSession*> SessionCache::get(ItemContext& item) {
  if (!session_ || run_id_ != item.run.run_id) {
    run_id_ = item.run.run_id;
    if (item.context.services == nullptr) {
      session_ = diag::Outcome<std::unique_ptr<SignoffSession>>{
          diag::make(session_codes::kNoSession, "this host opens no sign-off session")};
    } else if (item.run.top.empty()) {
      session_ = diag::Outcome<std::unique_ptr<SignoffSession>>{
          diag::make(session_codes::kNoSession, "the input has no single top cell")};
    } else {
      session_ = SignoffSession::open(item.request, *item.context.services, SessionOptions{item.context.magic_compat});
      if (session_->ok()) {
        auto loaded = session_->value()->load_top(item.run.top);
        if (!loaded.ok()) {
          session_ = diag::Outcome<std::unique_ptr<SignoffSession>>{loaded.error()};
        }
      }
    }
  }
  if (!session_->ok()) {
    return session_->error();
  }
  return session_->value().get();
}

ItemOutcome session_unavailable(const diag::Diagnostic& why) {
  ItemOutcome outcome;
  outcome.result = Result::not_run;
  outcome.messages.push_back(Message{why.code, "not run: " + why.text, std::nullopt});
  return outcome;
}

void add_engine_evaluators(RunContext& context, std::shared_ptr<SessionCache> sessions) {
  context.evaluators["magic-drc"] = [sessions](ItemContext& item) { return evaluate_magic_drc(item, *sessions); };
  context.evaluators["antenna"] = [sessions](ItemContext& item) { return evaluate_antenna(item, *sessions); };
}

}  // namespace hefesto::tapeout::signoff

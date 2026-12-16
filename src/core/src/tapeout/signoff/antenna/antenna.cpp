// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The antenna item (see hefesto/tapeout/signoff/antenna/antenna.hpp;
// design D7).
//
// In the session (top loaded): the feedback list is cleared, then
// `extract all` and `antennacheck`; every feedback area whose text starts
// with "Antenna error" becomes a marker (rule: the feedback text without
// its newline) in database units of the input. No violation: `pass`;
// violations: `fail` on a blocking item, `warning` on a warning item
// (gf180mcu's advisory check). A cancel before or between the two
// commands makes the item `not-run`.
//
// Owner: ENGINE.

#include "hefesto/tapeout/signoff/antenna/antenna.hpp"

#include <cmath>
#include <string>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/signoff/drc/magic_drc.hpp"
#include "hefesto/tapeout/signoff/session/session.hpp"
#include "tapeout/signoff/session/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

ProviderOutcome stopped(std::string_view code, std::string text) {
  ProviderOutcome outcome;
  outcome.result = Result::not_run;
  outcome.messages.push_back(Message{std::string{code}, std::move(text), std::nullopt});
  return outcome;
}

std::int64_t to_dbu(std::int64_t internal, double scale) {
  return static_cast<std::int64_t>(std::llround(static_cast<double>(internal) * scale * 1000.0));
}

std::string rule_of(const std::string& text) {
  std::string rule = text;
  while (!rule.empty() && (rule.back() == '\n' || rule.back() == ' ')) {
    rule.pop_back();
  }
  return rule;
}

}  // namespace

ProviderOutcome run_antenna(SignoffSession& session, const ItemSpec& spec, const std::atomic<bool>& cancel) {
  return run_antenna(session, spec, cancel, platform::Path{});
}

ProviderOutcome run_antenna(SignoffSession& session, const ItemSpec& spec, const std::atomic<bool>& cancel,
                            const platform::Path& extract_dir) {
  db::CellDef* root = session.root();
  if (root == nullptr) {
    return stopped(session_codes::kNoSession, "no top cell is loaded in the sign-off session");
  }
  if (cancel.load()) {
    return stopped(session_codes::kCancelled, "the antenna check was stopped (run cancelled)");
  }
  // The steps of the TAPEOUT-SIGNOFF-12 reference; the .ext files go to
  // `extract_dir` (the item's evidence folder), never the working directory.
  const std::string path = extract_dir.empty() ? std::string{} : "extract path " + quote_word(extract_dir.generic_string()) + "; ";
  if (auto r = session.run(path + "extract all"); !r.ok()) {
    return stopped(session_codes::kAntenna, "extract all failed: " +
                                                (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
  }
  editor::EditorState& editor = session.editor();
  (void)editor.feedback.clear(std::nullopt, &editor.highlights);
  if (cancel.load()) {
    return stopped(session_codes::kCancelled, "the antenna check was stopped (run cancelled)");
  }
  const std::string ext = extract_dir.empty() ? std::string{} : " " + quote_word((extract_dir / root->name()).generic_string());
  if (auto r = session.run("antennacheck" + ext); !r.ok()) {
    return stopped(session_codes::kAntenna, "antennacheck failed: " +
                                                (r.diagnostics.empty() ? std::string{} : r.diagnostics.back().text));
  }
  const double scale = session.output_scale();
  ProviderOutcome outcome;
  for (const auto& area : editor.feedback.areas()) {
    if (!area.message().starts_with("Antenna error")) {
      continue;
    }
    Marker marker;
    marker.rule = rule_of(area.message());
    marker.cell = root->name();
    marker.geometry.kind = GeometryKind::box;
    marker.geometry.points = {Point{to_dbu(area.area.x0, scale), to_dbu(area.area.y0, scale)},
                              Point{to_dbu(area.area.x1, scale), to_dbu(area.area.y1, scale)}};
    outcome.markers.push_back(std::move(marker));
  }
  outcome.result = outcome.markers.empty() ? Result::pass : failure_result(spec);
  outcome.messages.push_back(Message{std::string{session_codes::kAntenna},
                                     std::to_string(outcome.markers.size()) + " antenna violation areas", std::nullopt});
  return outcome;
}

}  // namespace hefesto::tapeout::signoff

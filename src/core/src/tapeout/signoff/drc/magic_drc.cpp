// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Magic DRC item and its text report (see
// hefesto/tapeout/signoff/drc/magic_drc.hpp; design D7).
//
// Owner: ENGINE.

#include "hefesto/tapeout/signoff/drc/magic_drc.hpp"

#include <cmath>
#include <cstdio>
#include <string>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/drc/check/basic_check.hpp"
#include "hefesto/drc/commands/reporting.hpp"
#include "hefesto/drc/engine/engine.hpp"
#include "hefesto/drc/rules/style.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/signoff/session/session.hpp"
#include "tapeout/signoff/session/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

constexpr std::string_view kSeparator = "----------------------------------------";

std::string coordinates(const std::pair<Point, Point>& box, double scale) {
  std::array<char, 160> line{};
  const int n = std::snprintf(line.data(), line.size(), " %.3f %.3f %.3f %.3f", static_cast<double>(box.first.x) * scale,
                              static_cast<double>(box.first.y) * scale, static_cast<double>(box.second.x) * scale,
                              static_cast<double>(box.second.y) * scale);
  return std::string{line.data(), n > 0 ? static_cast<std::size_t>(n) : 0U};
}

std::int64_t to_dbu(std::int64_t internal, double scale) {
  return static_cast<std::int64_t>(std::llround(static_cast<double>(internal) * scale * 1000.0));
}

// DRCCatchUp with a cancel flag polled inside and between squares.
bool catch_up(editor::EditorState& editor, const std::atomic<bool>& cancel) {
  const drc::CancelToken token{&cancel, nullptr};
  while (std::optional<drc::SquareResult> r = drc::process_square(editor, token)) {
    drc::commit(editor, *r);
    if (!r->cell_done) {
      drc::after_basic_check(editor, nullptr);
    }
    if (cancel.load()) {
      return false;
    }
  }
  return !cancel.load();
}

}  // namespace

Result failure_result(const ItemSpec& spec) noexcept {
  return spec.severity == Severity::warning ? Result::warning : Result::fail;
}

diag::Outcome<MagicDrcRun> collect_magic_drc(SignoffSession& session, const std::atomic<bool>& cancel) {
  db::CellDef* root = session.root();
  if (root == nullptr) {
    return diag::make(session_codes::kNoSession, "no top cell is loaded in the sign-off session");
  }
  MagicDrcRun run;
  if (!session.run("drc style drc(full)").ok()) {
    run.notes.push_back(Message{std::string{session_codes::kNoFullStyle},
                                "the technology has no DRC style drc(full); its current style was used", std::nullopt});
  }
  (void)session.run("drc euclidean on");
  editor::EditorState& editor = session.editor();
  if (auto s = drc::force_recheck(editor, *root, root->bbox()); !s.ok()) {
    return s.error();
  }
  if (!catch_up(editor, cancel)) {
    return diag::make(session_codes::kCancelled, "the Magic DRC check was stopped (run cancelled)");
  }
  drc::WhyOptions options;
  options.all = true;
  for (const drc::WhyGroup& group : drc::why_errors(editor, *root, root->bbox(), options)) {
    DrcWhy why{group.text, {}};
    for (const db::Rect& r : group.areas) {
      why.boxes.emplace_back(Point{r.x0, r.y0}, Point{r.x1, r.y1});
    }
    run.errors.push_back(std::move(why));
  }
  run.scale = session.output_scale();
  return run;
}

ProviderOutcome magic_drc_outcome(const MagicDrcRun& run, const ItemSpec& spec, std::string_view top) {
  ProviderOutcome outcome;
  std::size_t count = 0;
  for (const DrcWhy& why : run.errors) {
    for (const auto& box : why.boxes) {
      ++count;
      Marker marker;
      marker.rule = why.why;
      marker.cell = std::string{top};
      marker.geometry.kind = GeometryKind::box;
      marker.geometry.points = {Point{to_dbu(box.first.x, run.scale), to_dbu(box.first.y, run.scale)},
                                Point{to_dbu(box.second.x, run.scale), to_dbu(box.second.y, run.scale)}};
      outcome.markers.push_back(std::move(marker));
    }
  }
  outcome.result = count == 0 ? Result::pass : failure_result(spec);
  outcome.messages = run.notes;
  outcome.messages.push_back(Message{std::string{session_codes::kCount}, "[INFO]: COUNT: " + std::to_string(count),
                                     std::nullopt});
  return outcome;
}

ProviderOutcome run_magic_drc(SignoffSession& session, const ItemSpec& spec, const std::atomic<bool>& cancel) {
  auto run = collect_magic_drc(session, cancel);
  if (!run.ok()) {
    ProviderOutcome outcome;
    outcome.result = Result::not_run;
    outcome.messages.push_back(Message{run.error().code, run.error().text, std::nullopt});
    return outcome;
  }
  return magic_drc_outcome(run.value(), spec, "");
}

diag::Status format_magic_drc_report(std::string_view top, const DrcWhyList& errors, double scale, std::ostream& out) {
  std::size_t count = 0;
  out << top << '\n' << kSeparator << '\n';
  for (const DrcWhy& why : errors) {
    out << why.why << '\n' << kSeparator << '\n';
    for (const auto& box : why.boxes) {
      out << coordinates(box, scale) << '\n';
      ++count;
    }
    out << kSeparator << '\n';
  }
  out << "[INFO]: COUNT: " << count << '\n' << "[INFO]: Should be divided by 3 or 4\n\n";
  if (!out) {
    return diag::make(session_codes::kReport, "cannot write the Magic DRC report");
  }
  return diag::Done{};
}

}  // namespace hefesto::tapeout::signoff

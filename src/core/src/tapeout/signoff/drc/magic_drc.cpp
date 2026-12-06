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
#include "hefesto/cmd/value.hpp"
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

std::int64_t integer(const cmd::Value& value) {
  if (const auto* i = std::get_if<std::int64_t>(&value.data())) {
    return *i;
  }
  if (const auto* d = std::get_if<double>(&value.data())) {
    return static_cast<std::int64_t>(std::llround(*d));
  }
  return 0;
}

// Q-TAPEOUT-192: `drc style` copies Magic and succeeds on an unknown style
// (it only prints the list), so the style list itself says whether
// drc(full) can be selected.
bool has_full_style(const editor::EditorState& editor) {
  return drc::select_style(editor.drc.styles, "drc(full)").ok();
}

std::optional<std::pair<Point, Point>> box_of(const cmd::Value& value) {
  const auto* corners = std::get_if<cmd::Value::List>(&value.data());
  if (corners == nullptr || corners->size() != 4) {
    return std::nullopt;
  }
  return std::pair{Point{integer((*corners)[0]), integer((*corners)[1])},
                   Point{integer((*corners)[2]), integer((*corners)[3])}};
}

}  // namespace

DrcWhyList why_list(const cmd::Value& listall) {
  DrcWhyList out;
  const auto* list = std::get_if<cmd::Value::List>(&listall.data());
  if (list == nullptr) {
    return out;
  }
  for (std::size_t i = 0; i + 1 < list->size(); i += 2) {
    DrcWhy why{(*list)[i].to_string(), {}};
    if (const auto* boxes = std::get_if<cmd::Value::List>(&(*list)[i + 1].data())) {
      for (const cmd::Value& b : *boxes) {
        if (const auto box = box_of(b)) {
          why.boxes.push_back(*box);
        }
      }
    }
    out.push_back(std::move(why));
  }
  return out;
}

Result failure_result(const ItemSpec& spec) noexcept {
  return spec.severity == Severity::warning ? Result::warning : Result::fail;
}

diag::Outcome<MagicDrcRun> collect_magic_drc(SignoffSession& session, const std::atomic<bool>& cancel) {
  db::CellDef* root = session.root();
  if (root == nullptr) {
    return diag::make(session_codes::kNoSession, "no top cell is loaded in the sign-off session");
  }
  MagicDrcRun run;
  if (has_full_style(session.editor())) {
    (void)session.run("drc style drc(full)");
  } else {
    run.notes.push_back(Message{std::string{session_codes::kNoFullStyle},
                                "the technology has no DRC style drc(full); its current style was used", std::nullopt});
  }
  // tt's magic_drc.tcl: the box of `select top cell` is the area that
  // `drc check` marks and `drc listall why` rechecks.
  (void)session.run("drc euclidean on");
  if (auto r = session.run("drc check"); !r.ok()) {
    return r.diagnostics.empty() ? diag::make(session_codes::kNoSession, "drc check failed") : r.diagnostics.back();
  }
  if (!catch_up(session.editor(), cancel)) {
    return diag::make(session_codes::kCancelled, "the Magic DRC check was stopped (run cancelled)");
  }
  auto listed = session.run("drc listall why");
  if (!listed.ok()) {
    return listed.diagnostics.empty() ? diag::make(session_codes::kNoSession, "drc listall why failed")
                                      : listed.diagnostics.back();
  }
  run.errors = why_list(listed.value);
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

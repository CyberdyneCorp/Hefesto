// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's LVS state: chip, replace flow, edit watch (see
// lvs_status.hpp).
//
// Owner: SHELL (LVSFLOW, M9 R4; M9 R9).

#include "hefesto/shell/lvs_status.hpp"

#include <algorithm>
#include <tuple>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/run_host.hpp"
#include "hefesto/schem/session.hpp"
#include "hefesto/shell/drc_models.hpp"
#include "hefesto/view/window.hpp"

namespace hefesto::shell {

namespace {

StatusKind chip_kind(lvs::ChipState state) {
  switch (state) {
    case lvs::ChipState::match:
      return StatusKind::success;
    case lvs::ChipState::mismatch:
    case lvs::ChipState::error:
      return StatusKind::error;
    case lvs::ChipState::cancelled:
    case lvs::ChipState::stale:
      return StatusKind::warning;
    case lvs::ChipState::not_run:
      break;
  }
  return StatusKind::info;
}

bool same_mark(const undo::StepMark& a, const undo::StepMark& b) {
  return a.generation == b.generation && a.dropped == b.dropped && a.position == b.position;
}

constexpr std::string_view kBlanks = " \t\r\n";

// --- M9 R9 -------------------------------------------------------------------------------

/// A document history's undo mark: its position and the record before it.
std::pair<std::size_t, const void*> history_mark(const schem::DocumentHistory& history) {
  const std::size_t at = history.position;
  const void* step = at > 0 && at <= history.records.size() ? history.records[at - 1].get() : nullptr;
  return {at, step};
}

/// The root cell of the current window (empty: none).
std::string_view shown_cell(const editor::EditorState& editor) {
  const view::LayoutWindow* window = editor.windows.current();
  const db::CellDef* root = window != nullptr ? window->root() : nullptr;
  return root != nullptr ? std::string_view{root->name()} : std::string_view{};
}

std::string_view kind_title(lvs::ObjectRef::Kind kind) noexcept {
  switch (kind) {
    case lvs::ObjectRef::Kind::device:
      return "Device";
    case lvs::ObjectRef::Kind::pin:
      return "Pin";
    case lvs::ObjectRef::Kind::net:
      break;
  }
  return "Net";
}

/// The status text of a drawn probe: "Net /x1/n3: 4 areas highlighted".
std::string probe_message(const lvs::ProbeResult& probe, const LvsProbeView& view) {
  std::string text = std::string{kind_title(probe.request.kind)} + " " + probe.request.name + ": ";
  if (view.areas == 0) {
    text += view.not_shown > 0 ? "not in the shown layout" : "no layout counterpart";
  } else {
    text += std::to_string(view.areas) + (view.areas == 1 ? " area" : " areas") + " highlighted";
  }
  if (view.truncated) text += " (first " + std::to_string(kMaxProbeAreas) + ")";
  if (probe.partner) text += " · partner " + probe.partner->name;
  if (!probe.note.empty()) text += " · " + probe.note;
  return text;
}

}  // namespace

StatusChip lvs_chip(const lvs::StatusChip& chip) {
  return StatusChip{chip_kind(chip.state), chip.text};
}

namespace {

// Removes and returns the next command word of `line` (empty at the end
// of the command).
std::string_view next_word(std::string_view& line) {
  const std::size_t start = line.find_first_not_of(kBlanks);
  if (start == std::string_view::npos) return {};
  line.remove_prefix(start);
  if (line.front() == ';') return {};
  const std::size_t end = std::min(line.find_first_of(" \t\r\n;"), line.size());
  const std::string_view word = line.substr(0, end);
  line.remove_prefix(end);
  return word;
}

}  // namespace

bool is_lvs_line(std::string_view line) {
  const std::string_view word = next_word(line);
  if (word == "lvs" || word == "::lvs") {
    return next_word(line) != "probe";  // `lvs probe` leaves a run alone
  }
  if (word != "schematic" && word != "::schematic") return false;
  if (next_word(line) != "lvs") return false;
  const std::string_view option = next_word(line);
  return option != "-tolayout" && option != "-toschematic";  // the cross-probes leave a run alone
}

PromptDialog lvs_replace_dialog(std::string_view question) {
  PromptDialog dialog;
  dialog.title = "Replace the running LVS run?";
  dialog.text = std::string{question};
  dialog.buttons = {DialogButton{"Replace", kLvsReplaceAnswer, false}, DialogButton{"Keep running", 0, true}};
  return dialog;
}

LvsReplaceFlow::LvsReplaceFlow(lvs::Session& session, Confirm confirm)
    : session_(session), confirm_(std::move(confirm)) {}

LvsLineAction LvsReplaceFlow::offer(const std::string& line) {
  if (!is_lvs_line(line) || lvs::second_run(session_, lvs::FrontEnd::gui) != lvs::SecondRun::confirm) {
    return LvsLineAction::run;
  }
  if (pending_) {  // already confirmed: the newest line replaces the waiting one
    pending_ = line;
    return LvsLineAction::replacing;
  }
  const bool confirmed = confirm_ && confirm_(lvs_replace_dialog(lvs::replace_question(session_)));
  if (!confirmed) return LvsLineAction::kept;
  // False when the run ended while the dialog was open: the line still
  // waits for take_ready, since the command that ran it has not returned.
  (void)lvs::answer_replace(session_, true);
  pending_ = line;
  return LvsLineAction::replacing;
}

std::optional<std::string> LvsReplaceFlow::take_ready() {
  if (!pending_ || session_.running) return std::nullopt;
  return std::exchange(pending_, std::nullopt);
}

std::size_t LvsEditWatch::note_update(const undo::StepMark& now, std::string_view edit_cell) {
  const bool moved = last_ && !same_mark(*last_, now);
  last_ = now;
  if (!moved || edit_cell.empty()) return 0;
  return lvs::note_layout_edit(session_, edit_cell);
}

LvsShellLink::LvsShellLink(editor::EditorState& editor, platform::FileSystem* files, LvsReplaceFlow::Confirm confirm)
    : editor_(editor),
      files_(files),
      replace_(editor.lvs, std::move(confirm)),
      edits_(editor.lvs),
      schematic_edits_(editor.lvs) {
  editor_.lvs.host = &jobs_;
  // M9 R9: the probe's highlights on the M2 highlight layer. The client
  // shares the highlight state, so it may outlive the link.
  (void)highlight_.install(editor_.highlights);
}

LvsShellLink::~LvsShellLink() {
  if (editor_.lvs.host == &jobs_) editor_.lvs.host = nullptr;
}

std::optional<std::string> LvsShellLink::intercept(const std::string& line) {
  switch (replace_.offer(line)) {
    case LvsLineAction::replacing:
      return std::string{"Stopping the running LVS run; the new run starts when it has ended"};
    case LvsLineAction::kept:
      return std::string{"The running LVS run goes on; the new lvs was not started"};
    case LvsLineAction::run:
      break;
  }
  return std::nullopt;
}

void LvsShellLink::after_update() {
  const db::CellDef* cell = editor_.edit_cell;
  (void)edits_.note_update(editor_.undo.mark(), cell != nullptr ? std::string_view{cell->name()} : std::string_view{});
  (void)sync_probe();  // M9 R9: an `lvs probe` (browser or script) is drawn after its command
}

StatusChip LvsShellLink::chip() const {
  return lvs_chip(core_chip());
}

// --- M9 R9: schematic edits, the browser's document, cross-probing --------------------------

std::size_t LvsSchematicWatch::note_update(const schem::Session& schematics) {
  std::size_t marked = 0;
  std::map<schem::DocumentId, Mark> seen;
  for (const schem::OpenDocument& open : schematics.documents) {
    const auto history = schematics.edit.histories.find(open.id);
    Mark now;
    if (history != schematics.edit.histories.end()) std::tie(now.position, now.step) = history_mark(history->second);
    const auto before = marks_.find(open.id);
    if (before != marks_.end() && !(before->second == now) && !open.document.path.empty()) {
      marked += lvs::note_input_edit(session_, open.document.path.string());
    }
    seen.emplace(open.id, now);
  }
  marks_ = std::move(seen);  // closed documents are forgotten
  return marked;
}

std::optional<std::string> schematic_lvs_line(std::string_view cell, std::string_view schematic,
                                              std::string_view setup) {
  if (cell.empty() || schematic.empty()) return std::nullopt;
  // `schematic lvs` compares the active document, which is `schematic`.
  std::string line = "schematic lvs -layout " + command_word(cell);
  if (!setup.empty()) line += " " + command_word(setup);
  return line;
}

lvs::StatusChip LvsShellLink::core_chip() const {
  return lvs::layout_chip(editor_.lvs, shown_cell(editor_), files_);
}

std::optional<std::string> LvsShellLink::shown_document() const {
  return lvs::chip_document(editor_.lvs, shown_cell(editor_));
}

const lvs::LvsResult* LvsShellLink::shown_result() const {
  const std::optional<std::string> document = shown_document();
  if (!document) return nullptr;
  const auto it = editor_.lvs.last_results.find(*document);
  return it != editor_.lvs.last_results.end() ? &it->second : nullptr;
}

void LvsShellLink::request_redraw(const std::optional<db::Rect>& area) {
  if (area && highlight_.root() != nullptr) editor_.highlights.request(highlight_.root(), *area, true);
}

bool LvsShellLink::sync_probe() {
  const lvs::Session& session = editor_.lvs;
  if (session.probe_generation == probe_view_.generation) return false;
  LvsProbeView view;
  view.generation = session.probe_generation;
  const view::LayoutWindow* window = editor_.windows.current();
  const db::CellDef* root = window != nullptr ? window->root() : nullptr;
  LvsProbeAreas areas;
  if (session.probe) {
    const lvs::ProbeResult& probe = *session.probe;
    view.active = true;
    view.schematic = probe.schematic;
    if (root != nullptr && editor_.technology) {
      const db::DatabaseLock::Shared reading(editor_.database_lock);
      areas = lvs_probe_areas(*root, *editor_.technology, probe.request.kind, probe.layout,
                              editor_.drc.compat_settings().magic_compat, probe.layout_top);
    } else {
      areas.unresolved = probe.layout.size();
    }
  }
  view.areas = areas.areas.size();
  view.not_shown = areas.unresolved;
  view.truncated = areas.truncated;
  view.zoom = bounding_box(areas.areas);
  if (session.probe) view.message = probe_message(*session.probe, view);
  request_redraw(highlight_.set(root, std::move(areas.areas)));
  probe_view_ = std::move(view);
  return true;
}

}  // namespace hefesto::shell

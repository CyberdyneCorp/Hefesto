// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's LVS state: chip, replace flow, edit watch (see
// lvs_status.hpp).
//
// Owner: SHELL (LVSFLOW, M9 R4).

#include "hefesto/shell/lvs_status.hpp"

#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/run_host.hpp"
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

}  // namespace

StatusChip lvs_chip(const lvs::StatusChip& chip) {
  return StatusChip{chip_kind(chip.state), chip.text};
}

bool is_lvs_line(std::string_view line) {
  const std::size_t start = line.find_first_not_of(kBlanks);
  if (start == std::string_view::npos) return false;
  line.remove_prefix(start);
  const std::size_t end = line.find_first_of(" \t\r\n;");
  const std::string_view word = line.substr(0, end);
  return word == "lvs" || word == "::lvs";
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
    : editor_(editor), files_(files), replace_(editor.lvs, std::move(confirm)), edits_(editor.lvs) {
  editor_.lvs.host = &jobs_;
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
}

StatusChip LvsShellLink::chip() const {
  const view::LayoutWindow* window = editor_.windows.current();
  const db::CellDef* root = window != nullptr ? window->root() : nullptr;
  const std::string_view cell = root != nullptr ? std::string_view{root->name()} : std::string_view{};
  return lvs_chip(lvs::layout_chip(editor_.lvs, cell, files_));
}

}  // namespace hefesto::shell

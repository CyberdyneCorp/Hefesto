// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's LVS flow (openspec/changes/m9-lvs-simulation tasks 12.2,
// 12.3, 17.2; LVSFLOW, M9 R4): the job host that keeps the window drawing
// while a run waits on the background executor (progress, Interrupt card,
// cancel), the replace-with-confirmation of decision R3-11 (confirm and
// decline), the layout edit hook that makes the chip `LVS stale` and the
// six chip states. The netgen-compat setting changes none of it. Every
// netlist is Hefesto-authored.
//
// Owner: SHELL (LVSFLOW).

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/lvs/cmd/lvs_command.hpp"
#include "hefesto/lvs/cmd/run_host.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "hefesto/platform/task_executor.hpp"
#include "hefesto/shell/lvs_job_host.hpp"
#include "hefesto/shell/lvs_status.hpp"
#include "hefesto/undo/undo_log.hpp"

using namespace hefesto;
using namespace hefesto::shell;
using namespace std::chrono_literals;

namespace {

constexpr std::string_view kNetlist =
    ".subckt inv A Y VDD VSS\nM1 Y A VDD VDD pfet\nM2 Y A VSS VSS nfet\n.ends\n"
    ".subckt top A Y VDD VSS\nXinv1 A n VDD VSS inv\nXinv2 n Y VDD VSS inv\n.ends\n";

lvs::Circuit circuit(std::string name, lvs::FileNumber file) {
  lvs::Circuit c;
  c.source = lvs::Source{std::move(name), std::string{kNetlist}};
  lvs::ReadOptions options;
  options.file_number = file;
  const auto top = lvs::read_netlist(c.db, c.source, lvs::Format::spice, options);
  REQUIRE(top.ok());
  c.top = top.value();
  return c;
}

lvs::LvsJob job_for(std::string document, std::vector<std::string> layout_cells = {}) {
  lvs::LvsJob job;
  job.document = std::move(document);
  job.first = circuit("a.spice", 0);
  job.second = circuit("b.spice", 1);
  job.layout_cells = std::move(layout_cells);
  return job;
}

/// Runs each task on its own thread once released (or at once when
/// `released` starts true), as the window's background executor would.
class GatedExecutor final : public platform::TaskExecutor {
 public:
  explicit GatedExecutor(bool released = false) : released_(released) {}
  ~GatedExecutor() override { wait_idle(); }
  void release() { released_.store(true); }
  void submit(platform::Task task) override {
    threads_.emplace_back([this, task = std::move(task)] {
      while (!released_.load()) std::this_thread::sleep_for(1ms);
      task();
    });
  }
  void wait_idle() override {
    for (auto& t : threads_) {
      if (t.joinable()) t.join();
    }
  }

 private:
  std::atomic<bool> released_;
  std::vector<std::thread> threads_;
};

}  // namespace

// ------------------------------------------------------------ the job host

TEST_CASE("An LVS run leaves the window drawing until it completes", "[cap:lvs-command][req:Execution model]") {
  GatedExecutor tasks;
  lvs::Session session;
  LvsJobHost host;
  session.host = &host;
  std::vector<LvsJobState> seen;
  std::optional<std::string> ended;
  host.set_pump(
      [&] {
        if (const auto state = host.state()) seen.push_back(*state);
        if (seen.size() == 3) tasks.release();  // three frames drawn while it waits
      },
      1ms);
  host.set_on_end([&](std::string_view document, const lvs::LvsResult& result) {
    ended = std::string{document} + (result.clean ? " clean" : " not clean");
  });
  const auto result = lvs::run_job(tasks, session, job_for("a.spice"), {});
  REQUIRE(result.ok());
  CHECK(result.value().clean);
  REQUIRE(seen.size() >= 3);
  CHECK(seen.front().document == "a.spice");
  CHECK(seen.front().progress.empty());  // no pair has started yet
  CHECK_FALSE(host.busy());
  CHECK_FALSE(host.state());
  CHECK(ended == "a.spice clean");
  CHECK(lvs::status_chip(session, "a.spice", nullptr).text == "LVS match");
}

TEST_CASE("Interrupt cancels the running LVS run", "[cap:lvs-command][req:Execution model]") {
  GatedExecutor tasks;
  lvs::Session session;
  LvsJobHost host;
  session.host = &host;
  CHECK_FALSE(host.request_cancel());  // nothing runs
  bool asked = false;
  host.set_pump(
      [&] {
        if (!asked) {
          asked = true;
          CHECK(host.request_cancel());  // the Interrupt card
          CHECK(host.state()->cancel_requested);
          tasks.release();
        }
      },
      1ms);
  const auto result = lvs::run_job(tasks, session, job_for("a.spice"), {});
  REQUIRE(result.ok());
  CHECK(result.value().cancelled);
  CHECK(lvs::status_chip(session, "a.spice", nullptr).text == "LVS cancelled");
  // The next run is not stopped by the cancelled one's flag.
  GatedExecutor next{true};
  const auto again = lvs::run_job(next, session, job_for("a.spice"), {});
  REQUIRE(again.ok());
  CHECK(again.value().clean);
}

TEST_CASE("The LVS Interrupt card", "[cap:lvs-command][req:Execution model]") {
  LvsJobState state;
  state.document = "a.spice";
  state.elapsed = 1s;
  CHECK_FALSE(lvs_job_card(state));  // shown after kLongRunning only
  state.elapsed = 14s;
  state.progress = "3/7 inv vs inv";
  const auto card = lvs_job_card(state);
  REQUIRE(card);
  CHECK(card->title == "LVS a.spice · 14 s");
  CHECK(card->detail == "3/7 inv vs inv");
  state.cancel_requested = true;
  CHECK(lvs_job_card(state)->detail == "Stopping after the current pair");
  LvsJobHost host;
  host.run_started("a.spice", std::make_shared<std::atomic<bool>>(false));
  host.run_progress("1/2 inv vs inv");
  REQUIRE(host.state());
  CHECK(host.state()->progress == "1/2 inv vs inv");
}

// ------------------------------------------------------------ R3-11 in the GUI

TEST_CASE("A second lvs in the GUI replaces the running run after confirmation",
          "[cap:lvs-command][req:Execution model]") {
  GatedExecutor tasks;
  lvs::Session session;
  LvsJobHost host;
  session.host = &host;
  std::optional<PromptDialog> asked;
  LvsReplaceFlow flow{session, [&](const PromptDialog& dialog) {
                        asked = dialog;
                        return true;
                      }};
  CHECK(flow.offer("lvs a.spice b.spice") == LvsLineAction::run);  // nothing runs yet
  std::optional<LvsLineAction> action;
  host.set_pump(
      [&] {
        if (!action) {
          action = flow.offer("lvs c.spice b.spice");  // typed while the run waits
          CHECK_FALSE(flow.take_ready());               // the stopped run has not ended
          tasks.release();
        }
      },
      1ms);
  const auto first = lvs::run_job(tasks, session, job_for("a.spice"), {});
  REQUIRE(first.ok());
  CHECK(action == LvsLineAction::replacing);
  REQUIRE(asked);
  CHECK(asked->text == "An LVS run is in progress for a.spice. Stop it and start the new run?");
  CHECK(first.value().cancelled);
  CHECK(flow.take_ready() == "lvs c.spice b.spice");  // runs now
  CHECK_FALSE(flow.take_ready());
  GatedExecutor next{true};
  REQUIRE(lvs::run_job(next, session, job_for("c.spice"), {}).ok());
  CHECK(lvs::status_chip(session, "c.spice", nullptr).text == "LVS match");
}

TEST_CASE("Declining the replacement keeps the running run", "[cap:lvs-command][req:Execution model]") {
  GatedExecutor tasks;
  lvs::Session session;
  LvsJobHost host;
  session.host = &host;
  int asked = 0;
  LvsReplaceFlow flow{session, [&](const PromptDialog&) {
                        ++asked;
                        return false;
                      }};
  std::optional<LvsLineAction> action;
  host.set_pump(
      [&] {
        if (!action) {
          action = flow.offer("  lvs c.spice b.spice");
          CHECK_FALSE(session.cancel->load());
          CHECK(flow.offer("box 0 0 1 1") == LvsLineAction::run);  // not an lvs line
          tasks.release();
        }
      },
      1ms);
  const auto result = lvs::run_job(tasks, session, job_for("a.spice"), {});
  REQUIRE(result.ok());
  CHECK(action == LvsLineAction::kept);
  CHECK(asked == 1);
  CHECK(result.value().clean);  // not cancelled
  CHECK_FALSE(flow.take_ready());
  CHECK_FALSE(flow.waiting());
}

TEST_CASE("The replace dialog and lvs lines", "[cap:lvs-command][req:Execution model]") {
  const PromptDialog dialog = lvs_replace_dialog("An LVS run is in progress for inv.");
  REQUIRE(dialog.buttons.size() == 2);
  CHECK(dialog.buttons[0].label == "Replace");
  CHECK(dialog.buttons[0].answer == kLvsReplaceAnswer);
  CHECK(dialog.buttons[1].label == "Keep running");
  CHECK(dialog.buttons[1].primary);  // Return and Escape keep the run
  CHECK(is_lvs_line("lvs a b"));
  CHECK(is_lvs_line("::lvs a b"));
  CHECK(is_lvs_line("\tlvs;"));
  CHECK_FALSE(is_lvs_line("lvsx a b"));
  CHECK_FALSE(is_lvs_line("puts lvs"));
  CHECK_FALSE(is_lvs_line("lvs probe net 1 a"));
  CHECK_FALSE(is_lvs_line("  ::lvs probe clear"));
  CHECK(is_lvs_line("lvs probes.spice b.spice"));
  CHECK(is_lvs_line("schematic lvs -layout inv"));
  CHECK(is_lvs_line("::schematic lvs"));
  CHECK_FALSE(is_lvs_line("schematic lvs -tolayout net n1"));
  CHECK_FALSE(is_lvs_line("schematic lvs -toschematic net 1 n1"));
  CHECK_FALSE(is_lvs_line("schematic netlist -lvs"));
}

TEST_CASE("lvs probe during a run neither asks nor cancels", "[cap:lvs-command][req:Cross-probing]") {
  // Regression (M9 R9 review): `lvs probe` lines from the result browser
  // matched the R3-11 interception, so probing a row during a run offered
  // to replace the run and, on Replace, cancelled it.
  lvs::Session session;
  session.running = "inv";
  int asked = 0;
  LvsReplaceFlow flow{session, [&](const PromptDialog&) {
                        ++asked;
                        return true;
                      }};
  CHECK(flow.offer("lvs probe net 1 out") == LvsLineAction::run);
  CHECK(flow.offer("lvs probe clear") == LvsLineAction::run);
  CHECK(flow.offer("schematic lvs -tolayout net out") == LvsLineAction::run);
  CHECK(asked == 0);
  CHECK_FALSE(session.cancel->load());
  CHECK_FALSE(flow.waiting());
}

TEST_CASE("Run LVS's schematic lvs during a run asks to replace it", "[cap:lvs-command][req:Execution model]") {
  // Regression (M9 R9 review): the Run LVS button issues `schematic lvs
  // -layout <cell>`, which the R3-11 interception did not recognise, so a
  // click during a run was refused as a busy second run without asking.
  lvs::Session session;
  session.running = "inv";
  int asked = 0;
  LvsReplaceFlow flow{session, [&](const PromptDialog&) {
                        ++asked;
                        return false;  // Keep running
                      }};
  CHECK(flow.offer("schematic lvs -layout inv") == LvsLineAction::kept);
  CHECK(asked == 1);
  CHECK_FALSE(session.cancel->load());
}

// ------------------------------------------------------------ the chip

namespace {

// An undo event of `cell` (nullptr: a step that changes no cell, such as a
// box change or a testbench edit).
class CellEvent final : public undo::Event {
 public:
  explicit CellEvent(const db::CellDef* cell) : cell_(cell) {}
  void undo(editor::EditorState&) override {}
  void redo(editor::EditorState&) override {}
  [[nodiscard]] std::string describe() const override { return "cell event"; }
  [[nodiscard]] bool references(const db::CellDef& def) const override { return &def == cell_; }

 private:
  const db::CellDef* cell_;
};

void cell_step(undo::UndoLog& log, const db::CellDef* cell) {
  log.record(std::make_unique<CellEvent>(cell));
  REQUIRE(log.close_step());
}

}  // namespace

TEST_CASE("The LVS chip turns stale after an edit and clears on a rerun", "[cap:lvs-command][req:LVS status chip]") {
  GatedExecutor tasks{true};
  editor::EditorState editor;
  db::CellDef* inv = editor.cells.create("inv", 4).value();
  db::CellDef* other = editor.cells.create("other", 4).value();
  lvs::Session session;
  LvsEditWatch watch{session};
  CHECK(watch.note_update(editor.undo, inv) == 0);  // takes the mark
  REQUIRE(lvs::run_job(tasks, session, job_for("inv", {"inv"}), {}).ok());
  CHECK(lvs_chip(lvs::layout_chip(session, "inv", nullptr)) == StatusChip{StatusKind::success, "LVS match"});
  CHECK(watch.note_update(editor.undo, inv) == 0);  // no edit (a view command)
  cell_step(editor.undo, other);
  CHECK(watch.note_update(editor.undo, other) == 0);  // an edit of another cell
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS match");
  cell_step(editor.undo, inv);
  CHECK(watch.note_update(editor.undo, inv) == 1);  // paint metal1 in inv
  CHECK(lvs_chip(lvs::layout_chip(session, "inv", nullptr)) == StatusChip{StatusKind::warning, "LVS stale"});
  REQUIRE(lvs::run_job(tasks, session, job_for("inv", {"inv"}), {}).ok());
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS match");
  REQUIRE(editor.undo.undo(editor).ok());
  CHECK(watch.note_update(editor.undo, inv) == 1);  // an undo is an edit too
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS stale");
}

TEST_CASE("A step that changes no cell leaves the LVS result current", "[cap:lvs-command][req:LVS status chip]") {
  // Decision SO-1 (A), approved 2026-12-04: a box change, a `sim` testbench
  // edit or an `lvs probe` from the result browser moves the undo log but
  // names no cell, so the run stays current (it turned stale before M9 R10).
  GatedExecutor tasks{true};
  editor::EditorState editor;
  db::CellDef* inv = editor.cells.create("inv", 4).value();
  lvs::Session session;
  LvsEditWatch watch{session};
  CHECK(watch.note_update(editor.undo, inv) == 0);
  REQUIRE(lvs::run_job(tasks, session, job_for("inv", {"inv"}), {}).ok());
  cell_step(editor.undo, nullptr);  // a box change
  CHECK(watch.note_update(editor.undo, inv) == 0);
  REQUIRE(editor.undo.undo(editor).ok());  // undo of the box change
  CHECK(watch.note_update(editor.undo, inv) == 0);
  CHECK(lvs::layout_chip(session, "inv", nullptr).text == "LVS match");
}

TEST_CASE("The LVS chip's six states", "[cap:lvs-command][req:LVS status chip]") {
  lvs::StatusChip chip;
  chip.text = lvs::chip_text(lvs::ChipState::not_run, 0);
  CHECK(lvs_chip(chip) == StatusChip{StatusKind::info, "LVS not run"});
  chip.state = lvs::ChipState::match;
  chip.text = lvs::chip_text(chip.state, 0);
  CHECK(lvs_chip(chip) == StatusChip{StatusKind::success, "LVS match"});
  chip.state = lvs::ChipState::mismatch;
  chip.text = lvs::chip_text(chip.state, 3);
  CHECK(lvs_chip(chip) == StatusChip{StatusKind::error, "LVS mismatch (3)"});
  chip.state = lvs::ChipState::error;
  chip.text = lvs::chip_text(chip.state, 0);
  CHECK(lvs_chip(chip) == StatusChip{StatusKind::error, "LVS error"});
  chip.state = lvs::ChipState::cancelled;
  chip.text = lvs::chip_text(chip.state, 0);
  CHECK(lvs_chip(chip) == StatusChip{StatusKind::warning, "LVS cancelled"});
  chip.state = lvs::ChipState::stale;
  chip.text = lvs::chip_text(chip.state, 0);
  CHECK(lvs_chip(chip).label() == "▲ LVS stale");
}

TEST_CASE("The shell link installs its host and shows the run's chip", "[cap:lvs-command][req:LVS status chip]") {
  editor::EditorState editor;
  {
    LvsShellLink link{editor, nullptr, nullptr};
    CHECK(editor.lvs.host == &link.jobs());
    CHECK(link.chip().text == "LVS not run");  // no window, no run
    CHECK_FALSE(link.intercept("lvs a.spice b.spice"));  // nothing runs: the line runs
    link.after_update();  // no edit cell: nothing turns stale
    GatedExecutor tasks{true};
    REQUIRE(lvs::run_job(tasks, editor.lvs, job_for("a.spice"), {}).ok());
    CHECK(link.chip().text == "LVS match");  // a netlist-file run shows until a layout run
    editor.lvs.running = "a.spice";
    CHECK(link.intercept("lvs a.spice b.spice") ==  // no confirm function: declined
          "The running LVS run goes on; the new lvs was not started");
    editor.lvs.running.reset();
  }
  CHECK(editor.lvs.host == nullptr);
}

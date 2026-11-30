// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Ctrl-C and the Interrupt card during an Extract run (openspec/changes/
// m7-extraction task 16.1; user decision 2026-11-29): both reach one
// interrupt callback that requests the mask job's cancel first, then the
// console's Tcl interrupt. Before the fix ConsolePanel::on_key sent Ctrl-C
// straight to TclConsole::interrupt while the console ran `extract all`, so
// the job never saw its cancel flag and big.ext was rewritten (CI run
// 46200646478).
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/shell/canvas_controller.hpp"
#include "hefesto/shell/extract_button.hpp"

namespace shell = hefesto::shell;

#define INTERRUPT_TAGS "[cap:extract-commands][req:Progress and summary messages]"

namespace {

struct Recorder {
  std::vector<std::string> calls;
  bool job = false;
  bool console = false;

  shell::InterruptHooks hooks() {
    return shell::InterruptHooks{[this] {
                                   calls.emplace_back("cancel_job");
                                   return job;
                                 },
                                 [this] { return console; },
                                 [this] {
                                   calls.emplace_back("interrupt_console");
                                   return true;
                                 }};
  }
};

}  // namespace

TEST_CASE("Ctrl-C during an Extract run cancels the job before the console", INTERRUPT_TAGS) {
  Recorder r;
  r.job = true;
  r.console = true;  // `extract all`, typed or clicked, runs in the console
  REQUIRE(shell::ctrl_c_interrupts('C', shell::kModCtrl, r.console, false));
  const shell::InterruptOutcome out = shell::interrupt_running(r.hooks());
  CHECK(out.job_cancelled);
  CHECK(out.console_interrupted);
  CHECK(r.calls == std::vector<std::string>{"cancel_job", "interrupt_console"});
}

TEST_CASE("Ctrl-C with no job only interrupts the console", INTERRUPT_TAGS) {
  Recorder r;
  r.console = true;
  const shell::InterruptOutcome out = shell::interrupt_running(r.hooks());
  CHECK_FALSE(out.job_cancelled);
  CHECK(out.console_interrupted);
  CHECK(out.any());
}

TEST_CASE("the Interrupt card of a job outside the console cancels only the job", INTERRUPT_TAGS) {
  Recorder r;
  r.job = true;  // a menu-started GDS write: the card is shown, the console idle
  REQUIRE(shell::ctrl_c_interrupts('C', shell::kModCtrl, false, true));
  const shell::InterruptOutcome out = shell::interrupt_running(r.hooks());
  CHECK(out.job_cancelled);
  CHECK_FALSE(out.console_interrupted);
  CHECK(r.calls == std::vector<std::string>{"cancel_job"});
}

TEST_CASE("Ctrl-C interrupts only when something runs", INTERRUPT_TAGS) {
  CHECK_FALSE(shell::ctrl_c_interrupts('C', shell::kModCtrl, false, false));
  CHECK_FALSE(shell::ctrl_c_interrupts('C', shell::kModCtrl | shell::kModShift, true, true));
  CHECK_FALSE(shell::ctrl_c_interrupts('V', shell::kModCtrl, true, true));
  CHECK(shell::ctrl_c_interrupts('C', shell::kModCtrl, true, false));
}

TEST_CASE("missing interrupt hooks are skipped", INTERRUPT_TAGS) {
  const shell::InterruptOutcome out = shell::interrupt_running(shell::InterruptHooks{});
  CHECK_FALSE(out.any());
}

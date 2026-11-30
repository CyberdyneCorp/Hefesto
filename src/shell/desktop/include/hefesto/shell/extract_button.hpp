// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The top bar's "Extract" button (openspec/changes/m7-extraction/design.md
// D19, task 16.1): painted and disabled since M1, enabled in M7. A click
// runs `extract all` on the root of the active window as a typed command
// (Console echo, history, session log); the run reports through
// MaskSession::write_host, so the M5 host shows the running header, the
// Interrupt card after 2 s and cancels it. Enabled only when the session has
// an extract style (EditorState::extract.current), a root to extract and no
// job running; disabled otherwise with a tooltip that names what is missing.
//
// Toolkit-free and unit-tested (tests/unit/shell/m7_extract_button_test.cpp).
//
// Owner: SHELL.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::shell {

/// The command the button runs, as typed.
inline constexpr std::string_view kExtractCommand = "extract all";

/// What the button's state depends on.
struct ExtractButtonInput {
  std::string technology;                 // the session technology's name
  std::optional<std::string> style;       // the current extract style; nullopt: none
  std::optional<std::string> root;        // the active window's root cell; nullopt: no window
  bool job_running = false;               // a long read, write or extraction is running
};

struct ExtractButtonView {
  bool enabled = false;
  std::string tooltip;
  friend bool operator==(const ExtractButtonView&, const ExtractButtonView&) = default;
};

/// The button's state: enabled with "Extract <root>: extract all (style
/// <style>)", or disabled with the reason (no extract style in the
/// technology, no cell in the active window, a job running).
[[nodiscard]] ExtractButtonView extract_button_view(const ExtractButtonInput& input);

/// The input from a session: its technology, extract style and the active
/// window's root.
[[nodiscard]] ExtractButtonInput extract_button_input(const editor::EditorState& editor, bool job_running);

/// The line the window runs for a click, or nullopt when the button is
/// disabled (a click on a disabled button does nothing).
[[nodiscard]] std::optional<std::string> extract_click_line(const ExtractButtonView& view);

/// The status line the app prints after an --input script (CI capture):
/// "hefesto: extract button enabled|disabled: <tooltip>".
[[nodiscard]] std::string extract_button_status(const ExtractButtonView& view);

/// What Ctrl-C and a click on the Interrupt card act on (user decision
/// 2026-11-29): the running Extract (or other M5 mask) job first, so the
/// worker sees its cancel flag and leaves the previous .ext file, then the
/// console's Tcl command that started it.
struct InterruptHooks {
  std::function<bool()> cancel_job;         // MaskJobHost::request_cancel; true: a job took the cancel
  std::function<bool()> console_running;    // the Tcl console runs a command
  std::function<bool()> interrupt_console;  // TclConsole::interrupt
};

struct InterruptOutcome {
  bool job_cancelled = false;
  bool console_interrupted = false;
  [[nodiscard]] bool any() const noexcept { return job_cancelled || console_interrupted; }
};

/// Requests the job's cancel, then interrupts the console command when one
/// runs; a missing hook is skipped.
InterruptOutcome interrupt_running(const InterruptHooks& hooks);

/// Ctrl-C (and no other modifier) goes to interrupt_running while the
/// console runs a command or the Interrupt card is shown.
[[nodiscard]] bool ctrl_c_interrupts(int key, std::uint8_t modifiers, bool console_running, bool card_shown) noexcept;

/// The console panel's interrupt routing (ConsolePanel delegates Ctrl-C, a
/// click on the Interrupt card and the header's Interrupt to it; M7-R8-1):
/// while the console runs a command, the job's cancel first, then the Tcl
/// interrupt; with the console idle, the card's script or job interrupt
/// (the window's hook, which cancels the mask job first).
class ConsoleInterrupt {
 public:
  ConsoleInterrupt(std::function<bool()> console_running, std::function<bool()> interrupt_console);

  /// MaskJobHost::request_cancel (ConsolePanel::set_job_cancel).
  void set_job_cancel(std::function<bool()> cancel);
  /// The card of a script or job that is not the console's: `shown` tells
  /// whether it has one, `interrupt` stops it.
  void set_script(std::function<bool()> shown, std::function<void()> interrupt);

  /// The window's key hook: true when Ctrl-C was used.
  bool on_key(int key, std::uint8_t modifiers, bool card_shown);
  /// A click on the Interrupt card (and Ctrl-C).
  void card_clicked();
  /// The console header's Interrupt: true when something took it.
  bool console_run();

  /// The card's script interrupt was requested ("Stopping…").
  [[nodiscard]] bool script_requested() const noexcept { return script_requested_; }
  /// The card was hidden: the next script starts unrequested.
  void card_hidden() noexcept { script_requested_ = false; }

 private:
  std::function<bool()> console_running_;
  std::function<bool()> interrupt_console_;
  std::function<bool()> job_cancel_;
  std::function<bool()> script_shown_;
  std::function<void()> script_interrupt_;
  bool script_requested_ = false;
};

}  // namespace hefesto::shell

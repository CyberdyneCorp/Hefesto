// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the m13-operations desktop windows share (first-launch sheet,
// Settings > Privacy & Updates, the preview sheet, the New Project wizard;
// openspec/changes/m13-operations tasks 15.1-15.3): a utility window opened
// on request and destroyed between frames after its close was asked (as the
// Export Image dialog), label helpers in the forge tokens, and the text of
// a command's result. Raven-free: built from the raven_ui wrappers.
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "hefesto/cmd/command.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell::operations {

/// Runs one console line as a UI action (echoed in the console and logged)
/// and returns its result: MainWindow::run_script_action.
using RunLine = std::function<cmd::CommandResult(const std::string& line)>;

/// The value and the info messages a command printed, one per line.
[[nodiscard]] std::string command_output(const cmd::CommandResult& result);
/// Its warnings and errors as "error: CODE: text" lines; empty when none.
[[nodiscard]] std::string command_errors(const cmd::CommandResult& result);

/// One utility window with the open / close-at-next-sync cycle.
class OpsWindow {
 public:
  explicit OpsWindow(ScreenContext& ctx) : ctx_(ctx) {}
  ~OpsWindow();
  OpsWindow(const OpsWindow&) = delete;
  OpsWindow& operator=(const OpsWindow&) = delete;

  /// Creates the window when it is not open (true), else raises it (false).
  /// `on_close` runs when the user asks to close it (title bar, Cmd-W).
  bool open(std::string_view title, int width, int height, std::function<void()> on_close);
  /// Asks to destroy the window at the next sync().
  void request_close() noexcept { close_requested_ = true; }
  /// Between frames: destroys the window when asked; true when it closed.
  bool sync();
  [[nodiscard]] bool is_open() const noexcept { return window_ != nullptr; }
  [[nodiscard]] ui::Window* window() const noexcept { return window_.get(); }

 private:
  ScreenContext& ctx_;
  std::unique_ptr<ui::Window> window_;
  bool close_requested_ = false;
};

/// A label in the theme's secondary text, 12 px, wrapped.
[[nodiscard]] ui::Label body_label(const ScreenContext& ctx, std::string_view text);
/// A section caption in the theme's tertiary text, 11 px.
[[nodiscard]] ui::Label caption_label(const ScreenContext& ctx, std::string_view text);
/// A horizontal row with the board's 8 px spacing.
[[nodiscard]] ui::Box button_row();

}  // namespace hefesto::shell::operations

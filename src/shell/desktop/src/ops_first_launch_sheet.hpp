// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The first-launch "Privacy and updates" sheet (board
// docs/design/mockups/Operations.dc.html pin 1; model
// ops_first_launch_model.hpp; openspec/changes/m13-operations task 15.1).
// A utility window over the main window at the first desktop launch: the
// three choices with their data categories, "Preview what is sent…" and
// "Use These Settings". Its lines run through `run` (echoed in the
// console); when it is answered or closed, `finished` gets the choices so
// the NetworkGate lets the allowed operations run.
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "ops_first_launch_model.hpp"
#include "ops_window_support.hpp"

namespace hefesto::shell::operations {

class FirstLaunchSheet {
 public:
  using Finished = std::function<void(const ConsentChoices&)>;
  using OpenPreview = std::function<void()>;

  FirstLaunchSheet(ScreenContext& ctx, RunLine run, Finished finished, OpenPreview preview);

  /// Shows the sheet when the model says it is still to be answered.
  void show(FirstLaunchModel model);
  /// Between frames.
  void sync() { window_.sync(); }
  [[nodiscard]] bool is_open() const noexcept { return window_.is_open(); }

 private:
  void build();
  void add_crash_row(ui::Box& column, const FirstLaunchView& view);
  void add_switch_row(ui::Box& column, const ConsentCategory& category, bool checked, bool telemetry);
  void add_buttons(ui::Box& column);
  void update();
  void finish(const std::vector<std::string>& lines);

  ScreenContext& ctx_;
  RunLine run_;
  Finished finished_;
  OpenPreview preview_;
  OpsWindow window_;
  FirstLaunchModel model_{true};
  std::array<std::unique_ptr<ui::Button>, 3> crash_buttons_;
  std::vector<std::unique_ptr<ui::CheckBox>> switches_;
  std::vector<std::unique_ptr<ui::Button>> buttons_;
};

}  // namespace hefesto::shell::operations

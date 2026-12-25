// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run-set card of the Waveforms tab (M9 R11, task 17.2; DESIGN board
// docs/design/mockups/Waveforms.dc.html, pin 11), over the canvas, top left:
//
//   Run set · <id>                                               ✕
//   notice (no run set, no measurements)
//   point table: Point | State | <measurement>... | Spec
//   corner table: Corner | Verdict | <column>...      (corner run sets)
//   histogram of the Monte Carlo samples with the limit lines (Monte Carlo)
//   spec rows `<measurement> <limit>  <passes>  <yield>` and the yield line
//
// The model is RunSetView (hefesto/shell/runset_view.hpp); the card only
// draws it. The tables are rebuilt when their columns change (Raven tables
// cannot drop a column).
//
// Owner: SHELL (M9 R11, VIEWS).

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/shell/runset_view.hpp"
#include "raven_ui.hpp"
#include "screen_context.hpp"

namespace hefesto::shell {

class RunSetPanel {
 public:
  RunSetPanel(ScreenContext& ctx, std::function<void()> close);
  [[nodiscard]] ui::Widget& widget() noexcept { return root_; }
  void refresh(RunSetView view);

 private:
  void rebuild();
  void paint_histogram(ui::Painter& p, float w, float h, const ThemeTokens& t) const;
  void paint_specs(ui::Painter& p, float w, float h, const ThemeTokens& t) const;
  [[nodiscard]] std::unique_ptr<ui::Table> make_table(const std::vector<std::string>& columns, std::string_view name);

  ScreenContext& ctx_;
  std::function<void()> close_;
  RunSetView view_;
  std::vector<std::string> point_columns_;
  std::vector<std::string> corner_columns_;
  ui::Box root_ = ui::Box::vertical();
  ui::Panel background_;
  ui::Box column_ = ui::Box::vertical();
  ui::Box header_ = ui::Box::horizontal();
  std::vector<std::unique_ptr<ui::Painted>> painted_;
  std::unique_ptr<ui::Painted> title_;
  std::unique_ptr<ui::Painted> notice_;
  std::unique_ptr<ui::Table> points_;
  std::unique_ptr<ui::Table> corners_;
  std::unique_ptr<ui::Painted> histogram_;
  std::unique_ptr<ui::Painted> specs_;
};

}  // namespace hefesto::shell

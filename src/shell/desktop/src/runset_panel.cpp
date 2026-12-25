// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run-set card (see runset_panel.hpp).
//
// Owner: SHELL (M9 R11, VIEWS).

#include "runset_panel.hpp"

#include <algorithm>
#include <utility>

#include "screen_paint.hpp"
#include "side_panels.hpp"

namespace hefesto::shell {

namespace {

constexpr float kPadX = 14.0F;
constexpr float kCardWidth = 560.0F;
constexpr float kCardHeight = 440.0F;
constexpr float kTitleHeight = 36.0F;
constexpr float kLineHeight = 22.0F;
constexpr float kHistogramHeight = 84.0F;
constexpr float kSpecLine = 18.0F;

}  // namespace

RunSetPanel::RunSetPanel(ScreenContext& ctx, std::function<void()> close)
    : ctx_(ctx), close_(std::move(close)), background_(ui::Panel::create(ctx.tokens().surface1)) {
  header_.set_padding(kPadX, 4.0F, kPadX, 4.0F);
  header_.set_spacing(6.0F);
  title_ = make_painted(ctx_, [this](ui::Painter& p, float, float h, const ThemeTokens& t) {
    const std::string text = view_.run_set.empty() ? std::string{"Run set"} : "Run set · " + view_.run_set;
    p.text_centered_y(TextRole::body_strong, 0.0F, h / 2.0F, text, t.text_primary);
  });
  title_->set_size(-1.0F, kTitleHeight);
  title_->set_role(ui::Role::heading);
  header_.add(*title_, 1.0F);
  auto close_button = make_interactive(ctx_, [](ui::Painter& p, float w, float h, const ThemeTokens& t, bool hov,
                                                 bool foc) {
    paint::button(p, w, h, "✕", "", paint::ButtonStyle::secondary, paint::WidgetState{hov, foc, true, false}, t);
  });
  close_button->set_size(paint::button_width(ctx_.runtime, "✕", false), static_cast<float>(kButtonHeight));
  close_button->set_role(ui::Role::button);
  close_button->set_accessible_name("Close the run set");
  close_button->on_click([this](float, float) {
    if (close_) close_();
  });
  header_.add_centered(*close_button);
  painted_.push_back(std::move(close_button));
  notice_ = make_painted(ctx_, [this](ui::Painter& p, float, float h, const ThemeTokens& t) {
    p.text_centered_y(TextRole::small, kPadX, h / 2.0F, view_.notice, t.text_secondary);
  });
  notice_->set_size(-1.0F, kLineHeight);
  notice_->set_role(ui::Role::text);
  histogram_ = make_painted(ctx_, [this](ui::Painter& p, float w, float h, const ThemeTokens& t) {
    paint_histogram(p, w, h, t);
  });
  histogram_->set_size(-1.0F, kHistogramHeight);
  histogram_->set_role(ui::Role::image);
  histogram_->set_accessible_name("Monte Carlo histogram with the specification limits");
  specs_ = make_painted(ctx_, [this](ui::Painter& p, float w, float h, const ThemeTokens& t) { paint_specs(p, w, h, t); });
  specs_->set_role(ui::Role::text);
  specs_->set_accessible_name("Specifications and yield");
  background_.set_child(column_);
  root_.add(background_, 1.0F);
  root_.set_size(kCardWidth, kCardHeight);
  root_.set_accessible_name("Run set, corners, Monte Carlo and yield");
  rebuild();
}

std::unique_ptr<ui::Table> RunSetPanel::make_table(const std::vector<std::string>& columns, std::string_view name) {
  auto table = ui::Table::create();
  for (std::size_t i = 0; i < columns.size(); ++i) {
    table->add_column(columns[i], i == 0 ? 130.0F : 80.0F, i == 0 ? 1.0F : 0.0F, false);
  }
  table->set_ellipsize(true);
  table->set_accessible_name(name);
  return table;
}

void RunSetPanel::rebuild() {
  column_.clear();
  column_.add(header_);
  column_.add(*notice_);
  point_columns_ = view_.columns;
  corner_columns_ = view_.corner_columns;
  points_ = make_table(point_columns_, "Run-set points with their state, measurements and specification result");
  column_.add(*points_, 1.0F);
  corners_.reset();
  if (!corner_columns_.empty()) {
    corners_ = make_table(corner_columns_, "Corner states");
    column_.add(*corners_, 1.0F);
  }
  if (view_.histogram) column_.add(*histogram_);
  specs_->set_size(-1.0F, kSpecLine * static_cast<float>(view_.specs.size() + 1) + 6.0F);
  column_.add(*specs_);
}

void RunSetPanel::refresh(RunSetView view) {
  const bool shape_changed = view.columns != point_columns_ || view.corner_columns != corner_columns_ ||
                             view.histogram.has_value() != view_.histogram.has_value() ||
                             view.specs.size() != view_.specs.size();
  view_ = std::move(view);
  if (shape_changed) rebuild();
  points_->set_rows(static_cast<int>(view_.rows.size()), [this](int row, int column) -> std::string {
    const auto r = static_cast<std::size_t>(row);
    const auto c = static_cast<std::size_t>(column);
    if (r >= view_.rows.size()) return {};
    const RunSetPointRow& p = view_.rows[r];
    if (c == 0) return p.point;
    if (c == 1) return p.state;
    if (c - 2 < p.values.size()) return p.values[c - 2];
    return p.spec;
  });
  if (corners_) {
    corners_->set_rows(static_cast<int>(view_.corners.size()), [this](int row, int column) -> std::string {
      const auto r = static_cast<std::size_t>(row);
      const auto c = static_cast<std::size_t>(column);
      if (r >= view_.corners.size()) return {};
      const CornerStateRow& k = view_.corners[r];
      if (c == 0) return k.corner;
      if (c == 1) return k.verdict;
      return c - 2 < k.cells.size() ? k.cells[c - 2] : std::string{};
    });
  }
  background_.set_fill(ctx_.tokens().surface1);
  for (ui::Painted* w : {title_.get(), notice_.get(), histogram_.get(), specs_.get()}) w->invalidate();
  notice_->set_visible(!view_.notice.empty());
}

void RunSetPanel::paint_histogram(ui::Painter& p, float w, float h, const ThemeTokens& t) const {
  if (!view_.histogram || view_.histogram->bars.empty()) return;
  const HistogramView& hist = *view_.histogram;
  const float x0 = kPadX;
  const float width = std::max(1.0F, w - 2.0F * kPadX);
  const float plot_h = h - kLineHeight;
  p.fill(x0, 0.0F, width, plot_h, 4.0F, t.canvas);
  std::size_t top = 1;
  for (const HistogramBar& b : hist.bars) top = std::max(top, b.count);
  const double lo = hist.bars.front().lo;
  const double hi = std::max(hist.bars.back().hi, lo + 1e-30);
  const auto px = [&](double x) { return x0 + static_cast<float>((x - lo) / (hi - lo)) * width; };
  const float bar_w = width / static_cast<float>(hist.bars.size());
  for (std::size_t i = 0; i < hist.bars.size(); ++i) {
    const float bh = (plot_h - 6.0F) * static_cast<float>(hist.bars[i].count) / static_cast<float>(top);
    p.fill(x0 + bar_w * static_cast<float>(i) + 1.0F, plot_h - bh, std::max(1.0F, bar_w - 2.0F), bh, 0.0F, t.info);
  }
  for (const double limit : hist.limits) {
    if (limit < lo || limit > hi) continue;
    p.line(px(limit), 2.0F, px(limit), plot_h - 2.0F, 1.5F, t.danger);
  }
  p.text_centered_y(TextRole::small, kPadX, plot_h + kLineHeight / 2.0F, hist.measurement + "  " + hist.summary,
                    t.text_secondary);
}

void RunSetPanel::paint_specs(ui::Painter& p, float, float, const ThemeTokens& t) const {
  float y = kSpecLine / 2.0F;
  for (const SpecYieldRow& s : view_.specs) {
    p.text_centered_y(TextRole::small, kPadX, y, s.measurement + " " + s.limit + "   " + s.passes + "   " + s.yield,
                      t.text_primary);
    y += kSpecLine;
  }
  const std::string line = view_.yield_line.empty() ? std::string{"No specifications: sim spec add <measurement> ..."}
                                                     : view_.yield_line;
  p.text_centered_y(TextRole::small, kPadX, y, line, view_.yield_line.empty() ? t.text_tertiary : t.text_primary);
}

}  // namespace hefesto::shell

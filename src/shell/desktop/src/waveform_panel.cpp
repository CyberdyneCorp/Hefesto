// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waveform viewer card and the testbench panel (see waveform_panel.hpp).
//
// Owner: SHELL (M9 R10).

#include "waveform_panel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include "screen_paint.hpp"
#include "side_panels.hpp"

namespace hefesto::shell {

namespace {

constexpr float kPadX = 14.0F;
constexpr float kCardWidth = 640.0F;  // the board's viewer card
constexpr float kCardHeight = 440.0F;  // fits the canvas of a 1440 x 900 window with the Console open
constexpr float kTitleHeight = 36.0F;
constexpr float kLineHeight = 22.0F;
constexpr float kPlotHeight = 180.0F;
constexpr float kAxisHeight = 20.0F;
constexpr float kPlotPad = 8.0F;
constexpr int kTicks = 5;
constexpr std::size_t kMaxTraceColors = 6;

// Trace colors by index: the accent, then the status tokens.
Rgba trace_color(const ThemeTokens& t, std::size_t index) {
  const std::array<Rgba, kMaxTraceColors> colors{t.accent, t.info, t.success, t.warning, t.danger, t.accent_soft};
  return colors[index % colors.size()];
}

// The y value as drawn: log10 on a log axis (nothing for y <= 0).
double drawn_y(double y, bool log) {
  if (!log) return y;
  return y > 0.0 ? std::log10(y) : std::numeric_limits<double>::quiet_NaN();
}

// The y range of `values` (a flat trace gets a unit range around it).
std::pair<double, double> y_range(const std::vector<std::vector<double>>& values) {
  double lo = 0.0;
  double hi = 0.0;
  bool any = false;
  for (const auto& v : values) {
    for (const double y : v) {
      if (!std::isfinite(y)) continue;
      lo = any ? std::min(lo, y) : y;
      hi = any ? std::max(hi, y) : y;
      any = true;
    }
  }
  if (hi - lo < 1e-30) return {lo - 0.5, hi + 0.5};
  const double margin = (hi - lo) * 0.05;
  return {lo - margin, hi + margin};
}

std::string value_text(const std::optional<double>& v, std::string_view unit) {
  return v ? si_label(*v, unit) : std::string{"–"};
}

}  // namespace

WaveformPanel::WaveformPanel(ScreenContext& ctx, WaveformViewer& viewer, WaveformPanelActions actions)
    : ctx_(ctx), viewer_(viewer), actions_(std::move(actions)), background_(ui::Panel::create(ctx.tokens().surface1)) {
  build_header();
  build_plot();
  build_table();
  background_.set_child(column_);
  root_.add(background_, 1.0F);
  root_.set_size(kCardWidth, kCardHeight);
  root_.set_accessible_name("Waveforms");
  reset_rows();
}

std::unique_ptr<ui::Painted> WaveformPanel::make_button(std::string label, std::string tooltip,
                                                        std::function<void()> click) {
  auto button = make_interactive(ctx_, [label](ui::Painter& p, float w, float h, const ThemeTokens& t, bool hov,
                                               bool foc) {
    paint::button(p, w, h, label, "", paint::ButtonStyle::secondary, paint::WidgetState{hov, foc, true, false}, t);
  });
  button->set_size(paint::button_width(ctx_.runtime, label, false), static_cast<float>(kButtonHeight));
  button->set_role(ui::Role::button);
  button->set_accessible_name(label);
  button->set_tooltip(tooltip);
  button->on_click([on_click = std::move(click)](float, float) {
    if (on_click) on_click();
  });
  return button;
}

void WaveformPanel::build_header() {
  ui::Box header = ui::Box::horizontal();
  header.set_padding(kPadX, 4.0F, kPadX, 4.0F);
  header.set_spacing(6.0F);
  title_ = make_painted(ctx_, [this](ui::Painter& p, float, float h, const ThemeTokens& t) {
    const std::string text = job_.empty() ? std::string{"Waveforms"} : "Waveforms · " + job_;
    p.text_centered_y(TextRole::body_strong, 0.0F, h / 2.0F, text, t.text_primary);
  });
  title_->set_size(-1.0F, kTitleHeight);
  title_->set_role(ui::Role::heading);
  header.add(*title_, 1.0F);
  const auto add = [&](std::string label, std::string tooltip, std::function<void()> click) {
    auto b = make_button(std::move(label), std::move(tooltip), std::move(click));
    header.add_centered(*b);
    painted_.push_back(std::move(b));
  };
  add("Probe", "Add the trace of the selected net: the paint under the box (layout) or the schematic selection",
      [this] { if (actions_.probe) actions_.probe(); });
  add("Mode", "Complex display of the selected trace: db, mag, phase, re, im", [this] { cycle_mode(); });
  add("Fit", "Fit all (f)", [this] {
    viewer_.fit();
    plot_->invalidate();
  });
  add("Clear", "Remove the traces and the cross-probe highlights", [this] { if (actions_.clear) actions_.clear(); });
  add("Run set", "Run-set table, corner states, Monte Carlo histogram, specifications and yield",
      [this] { if (actions_.runset) actions_.runset(); });
  add("✕", "Close the waveforms", [this] { if (actions_.close) actions_.close(); });
  column_.add(header);
  notice_ = make_painted(ctx_, [this](ui::Painter& p, float, float h, const ThemeTokens& t) {
    p.text_centered_y(TextRole::small, kPadX, h / 2.0F, notice_text_, t.text_secondary);
  });
  notice_->set_size(-1.0F, kLineHeight);
  notice_->set_role(ui::Role::text);
  column_.add(*notice_);
}

void WaveformPanel::build_plot() {
  plot_ = make_painted(ctx_, [this](ui::Painter& p, float w, float h, const ThemeTokens& t) { paint_plot(p, w, h, t); });
  plot_->set_size(-1.0F, kPlotHeight);
  plot_->set_role(ui::Role::image);
  plot_->set_accessible_name("Waveform plot: click places cursor A, secondary click cursor B");
  plot_->on_click([this](float x, float) { place_cursor(x, false); });
  plot_->on_context([this](float x, float) { place_cursor(x, true); });
  column_.add(*plot_);
  readout_ = make_painted(ctx_, [this](ui::Painter& p, float, float h, const ThemeTokens& t) {
    const CursorReadout r = viewer_.readout();
    std::string text = "A " + value_text(r.a, r.x_unit) + "   B " + value_text(r.b, r.x_unit);
    if (!r.delta_text().empty()) text += "   " + r.delta_text();
    if (!r.inverse_text().empty()) text += "   " + r.inverse_text();
    p.text_centered_y(TextRole::small, kPadX, h / 2.0F, text, t.text_primary);
  });
  readout_->set_size(-1.0F, kLineHeight);
  readout_->set_role(ui::Role::text);
  column_.add(*readout_);
}

void WaveformPanel::build_table() {
  table_ = ui::Table::create();
  table_->add_column("Trace", 260.0F, 1.0F, false);
  table_->add_column("A", 100.0F, 0.0F, false);
  table_->add_column("B", 100.0F, 0.0F, false);
  table_->add_column("ΔY", 100.0F, 0.0F, false);
  table_->set_ellipsize(true);
  table_->set_accessible_name("Traces with their values at cursors A and B");
  table_->on_select([this](int row) {
    viewer_.select(static_cast<std::size_t>(row));
    if (actions_.select) actions_.select(static_cast<std::size_t>(row));
    plot_->invalidate();
  });
  column_.add(*table_, 1.0F);
}

std::string WaveformPanel::cell_text(int row, int column) const {
  const auto index = static_cast<std::size_t>(row);
  if (column == 0) {
    const bool live = index < viewer_.size() && viewer_.traces()[index].live;
    return viewer_.legend(index) + (live ? "  (live)" : "");
  }
  const CursorReadout r = viewer_.readout();
  if (index >= r.traces.size() || index >= viewer_.size()) return {};
  const std::string unit{unit_of(viewer_.traces()[index].type)};
  const TraceReadout& t = r.traces[index];
  if (column == 1) return value_text(t.at_a, unit);
  if (column == 2) return value_text(t.at_b, unit);
  return value_text(t.delta, unit);
}

void WaveformPanel::reset_rows() {
  table_->set_rows(static_cast<int>(viewer_.size()), [this](int row, int column) { return cell_text(row, column); });
}

void WaveformPanel::paint_plot(ui::Painter& p, float w, float h, const ThemeTokens& t) {
  plot_width_ = std::max(1.0F, w - 2.0F * kPlotPad);
  p.fill(kPlotPad, 0.0F, plot_width_, h - kAxisHeight, 4.0F, t.canvas);
  p.push_clip(kPlotPad, 0.0F, plot_width_, h - kAxisHeight);
  // M9 R11: one band per stacked panel, sharing the x axis.
  const float band = (h - kAxisHeight) / static_cast<float>(viewer_.panels());
  for (std::size_t k = 1; k < viewer_.panels(); ++k) {
    p.line(kPlotPad, band * static_cast<float>(k), kPlotPad + plot_width_, band * static_cast<float>(k), 1.0F,
           t.border);
  }
  for (std::size_t i = 0; i < viewer_.size(); ++i) {
    paint_trace(p, i, band * static_cast<float>(viewer_.traces()[i].panel), band, t);
  }
  paint_cursors(p, w, h - kAxisHeight, t);
  p.pop_clip();
  paint_axis(p, w, h, t);
  if (viewer_.size() == 0) {
    p.text_centered_y(TextRole::small, kPadX + 8.0F, (h - kAxisHeight) / 2.0F,
                      "No traces: run a simulation (Simulate), then probe a net", t.text_tertiary);
  }
}

void WaveformPanel::paint_trace(ui::Painter& p, std::size_t index, float y0, float h, const ThemeTokens& t) const {
  const WaveformTrace& trace = viewer_.traces()[index];
  if (trace.missing) return;  // a placeholder: listed in the table only
  const std::vector<double> shown = displayed(trace);
  // On a log axis the samples <= 0 are left out (not drawn).
  std::vector<double> xs;
  std::vector<double> ys;
  for (std::size_t i = 0; i < shown.size() && i < trace.x.size(); ++i) {
    const double v = drawn_y(shown[i], viewer_.y_log());
    if (!std::isnan(v)) {
      xs.push_back(trace.x[i]);
      ys.push_back(v);
    }
  }
  const auto [lo, hi] = y_range({ys});
  const XRange& r = viewer_.range();
  const auto columns = static_cast<std::size_t>(plot_width_);
  const TraceDrawing d = decimate(xs, ys, r.lo, r.hi, columns);
  const auto px = [&](double x) { return kPlotPad + static_cast<float>((x - r.lo) / (r.hi - r.lo)) * plot_width_; };
  const auto py = [&](double v) { return y0 + h - static_cast<float>((v - lo) / (hi - lo)) * h; };
  const bool selected = viewer_.selected() == index;
  const Rgba color = trace_color(t, index);
  const float thick = selected ? 2.5F : 1.5F;
  for (std::size_t i = 1; i < d.points.size(); ++i) {
    p.line(px(d.points[i - 1].first), py(d.points[i - 1].second), px(d.points[i].first), py(d.points[i].second),
           thick, color);
  }
  // Decimated: one vertical span per column, joined to its neighbours.
  for (std::size_t i = 0; i < d.spans.size(); ++i) {
    const auto x = kPlotPad + static_cast<float>(d.spans[i].column) + 0.5F;
    p.line(x, py(d.spans[i].lo), x, py(d.spans[i].hi) - 0.5F, thick, color);
    if (i > 0) p.line(x - 1.0F, py(d.spans[i - 1].hi), x, py(d.spans[i].lo), thick, color);
  }
}

void WaveformPanel::paint_axis(ui::Painter& p, float, float h, const ThemeTokens& t) const {
  const XRange& r = viewer_.range();
  const std::string unit{unit_of(viewer_.scale_type())};
  for (int i = 0; i <= kTicks; ++i) {
    const double x = r.lo + (r.hi - r.lo) * static_cast<double>(i) / kTicks;
    const float px = kPlotPad + plot_width_ * static_cast<float>(i) / kTicks;
    const std::string label = si_label(x);
    const float tw = p.text_width(TextRole::meta, label);
    p.text_centered_y(TextRole::meta, std::clamp(px - tw / 2.0F, kPlotPad, kPlotPad + plot_width_ - tw),
                      h - kAxisHeight / 2.0F, label, t.text_tertiary);
  }
  if (!unit.empty()) p.text_centered_y(TextRole::meta, kPlotPad + 2.0F, 10.0F, unit, t.text_tertiary);
}

void WaveformPanel::paint_cursors(ui::Painter& p, float, float h, const ThemeTokens& t) const {
  const XRange& r = viewer_.range();
  const auto draw = [&](const std::optional<double>& x, std::string_view name, const Rgba& c) {
    if (!x) return;
    const float px = kPlotPad + static_cast<float>((*x - r.lo) / (r.hi - r.lo)) * plot_width_;
    p.line(px, 0.0F, px, h, 1.0F, c);
    p.text(TextRole::meta, px + 3.0F, 2.0F, name, c);
  };
  draw(viewer_.cursor_a(), "A", t.accent);
  draw(viewer_.cursor_b(), "B", t.info);
}

void WaveformPanel::place_cursor(float x, bool b) {
  const XRange& r = viewer_.range();
  const double at = r.lo + (r.hi - r.lo) * static_cast<double>(std::clamp((x - kPlotPad) / plot_width_, 0.0F, 1.0F));
  if (b) {
    viewer_.set_cursor_b(at);
  } else {
    viewer_.set_cursor_a(at);
  }
  refresh(job_, notice_text_);
}

void WaveformPanel::cycle_mode() {
  const std::optional<std::size_t> s = viewer_.selected();
  if (!s || !viewer_.traces()[*s].complex()) return;
  static constexpr std::array<ComplexMode, 5> kOrder{ComplexMode::db, ComplexMode::mag, ComplexMode::phase,
                                                     ComplexMode::re, ComplexMode::im};
  const auto it = std::find(kOrder.begin(), kOrder.end(), viewer_.traces()[*s].mode);
  const auto next = static_cast<std::size_t>(it - kOrder.begin() + 1) % kOrder.size();
  (void)viewer_.set_mode(*s, kOrder[next]);
  refresh(job_, notice_text_);
}

void WaveformPanel::refresh(const std::string& job, const std::string& notice) {
  job_ = job;
  notice_text_ = notice;
  background_.set_fill(ctx_.tokens().surface1);
  reset_rows();
  if (viewer_.selected()) table_->set_selected(static_cast<int>(*viewer_.selected()));
  for (auto& w : painted_) w->invalidate();
  for (ui::Painted* w : {title_.get(), notice_.get(), plot_.get(), readout_.get()}) w->invalidate();
}

// ---- TestbenchPanel ------------------------------------------------------------------------

TestbenchPanel::TestbenchPanel(ScreenContext& ctx, TestbenchPanelActions actions)
    : ctx_(ctx), actions_(std::move(actions)), background_(ui::Panel::create(ctx.tokens().surface1)) {
  ui::Box header = ui::Box::horizontal();
  header.set_padding(kPadX, 4.0F, kPadX, 4.0F);
  auto title = make_painted(ctx_, [](ui::Painter& p, float, float h, const ThemeTokens& t) {
    p.text_centered_y(TextRole::body_strong, 0.0F, h / 2.0F, "Simulate", t.text_primary);
  });
  title->set_size(-1.0F, kTitleHeight);
  title->set_role(ui::Role::heading);
  header.add(*title, 1.0F);
  painted_.push_back(std::move(title));
  column_.add(header);
  notice_ = make_painted(ctx_, [this](ui::Painter& p, float, float h, const ThemeTokens& t) {
    p.text_centered_y(TextRole::small, kPadX, h / 2.0F, view_.notice, t.warning_text);
  });
  notice_->set_size(-1.0F, kLineHeight);
  notice_->set_role(ui::Role::text);
  column_.add(*notice_);
  table_ = ui::Table::create();
  table_->add_column("Testbench", 120.0F, 0.0F, false);
  table_->add_column("DUT", 140.0F, 1.0F, false);
  table_->add_column("Corner", 80.0F, 0.0F, false);
  table_->add_column("Analyses", 160.0F, 0.0F, false);
  table_->set_ellipsize(true);
  table_->set_accessible_name("Testbenches of the session");
  column_.add(*table_, 1.0F);
  ui::Box buttons = ui::Box::horizontal();
  buttons.set_padding(kPadX, 6.0F, kPadX, 8.0F);
  buttons.set_spacing(6.0F);
  for (std::size_t i = 0; i < 3; ++i) {
    auto b = make_interactive(ctx_, [this, i](ui::Painter& p, float w, float h, const ThemeTokens& t, bool hov,
                                              bool foc) {
      const bool shown = i < view_.actions.size();
      const bool enabled = shown && view_.actions[i].enabled;
      const std::string label = shown ? view_.actions[i].label : std::string{};
      if (shown) paint::button(p, w, h, label, "", i == 0 ? paint::ButtonStyle::primary : paint::ButtonStyle::secondary,
                               paint::WidgetState{hov && enabled, foc, enabled, false}, t);
    });
    b->set_size(paint::button_width(ctx_.runtime, "Simulate schematic", false), static_cast<float>(kButtonHeight));
    b->set_role(ui::Role::button);
    b->on_click([this, i](float, float) {
      if (i < view_.actions.size() && view_.actions[i].enabled && actions_.run) actions_.run(view_.actions[i].command);
    });
    buttons.add_centered(*b);
    painted_.push_back(std::move(b));
  }
  column_.add(buttons);
  background_.set_child(column_);
  root_.add(background_, 1.0F);
  root_.set_size(560.0F, 300.0F);
  root_.set_accessible_name("Simulate: testbench panel");
}

void TestbenchPanel::refresh(TestbenchPanelView view) {
  view_ = std::move(view);
  table_->set_rows(static_cast<int>(view_.rows.size()), [this](int row, int column) -> std::string {
    const auto i = static_cast<std::size_t>(row);
    if (i >= view_.rows.size()) return {};
    const TestbenchRow& r = view_.rows[i];
    std::string analyses;
    for (const std::string& a : r.analyses) analyses += (analyses.empty() ? "" : "; ") + a;
    const std::array<std::string, 4> cells{r.name, r.dut + (r.pdk.empty() ? "" : " · " + r.pdk), r.corner, analyses};
    return cells[static_cast<std::size_t>(std::clamp(column, 0, 3))];
  });
  for (std::size_t i = 0; i < painted_.size(); ++i) {
    const std::size_t action = i >= 1 ? i - 1 : view_.actions.size();
    if (action < view_.actions.size()) {
      painted_[i]->set_accessible_name(view_.actions[action].label);
      painted_[i]->set_tooltip(view_.actions[action].tooltip);
    }
    painted_[i]->set_visible(i == 0 || action < view_.actions.size());
    painted_[i]->invalidate();
  }
  notice_->set_visible(!view_.notice.empty());
  notice_->invalidate();
  background_.set_fill(ctx_.tokens().surface1);
}

}  // namespace hefesto::shell

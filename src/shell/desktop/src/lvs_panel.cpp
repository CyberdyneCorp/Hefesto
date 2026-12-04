// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The LVS result browser card (see lvs_panel.hpp).
//
// Owner: SHELL (M9 R9).

#include "lvs_panel.hpp"

#include <sstream>
#include <utility>

#include "hefesto/shell/lvs_probe.hpp"
#include "screen_paint.hpp"
#include "side_panels.hpp"

namespace hefesto::shell {

namespace {

constexpr float kPadX = 14.0F;
constexpr float kCardWidth = 440.0F;   // the board's browser card
constexpr float kCardHeight = 480.0F;
constexpr float kTitleHeight = 36.0F;
constexpr float kLineHeight = 22.0F;
constexpr float kNoticeHeight = 64.0F;

std::vector<std::string> split_lines(const std::string& text) {
  std::vector<std::string> out;
  std::istringstream in{text};
  for (std::string line; std::getline(in, line);) out.push_back(line);
  return out;
}

}  // namespace

LvsPanel::LvsPanel(ScreenContext& ctx, LvsPanelActions actions)
    : ctx_(ctx),
      actions_(std::move(actions)),
      background_(ui::Panel::create(ctx.tokens().surface1)),
      tabs_(ui::Tabs::create()) {
  build_header();
  build_body();
  background_.set_child(column_);
  root_.add(background_, 1.0F);
  root_.set_size(kCardWidth, kCardHeight);
  root_.set_accessible_name("LVS results");
  reset_rows();
}

std::unique_ptr<ui::Painted> LvsPanel::make_button(std::string label, std::string tooltip,
                                                   std::function<bool()> enabled, std::function<void()> click) {
  auto button = make_interactive(ctx_, [label, enabled](ui::Painter& p, float w, float h, const ThemeTokens& t,
                                                        bool hov, bool foc) {
    paint::button(p, w, h, label, "", paint::ButtonStyle::secondary, paint::WidgetState{hov, foc, enabled(), false},
                  t);
  });
  button->set_size(paint::button_width(ctx_.runtime, label, false), static_cast<float>(kButtonHeight));
  button->set_role(ui::Role::button);
  button->set_accessible_name(label);
  button->set_tooltip(tooltip);
  button->on_click([is_enabled = std::move(enabled), on_click = std::move(click)](float, float) {
    if (is_enabled()) on_click();
  });
  return button;
}

void LvsPanel::build_header() {
  ui::Box header = ui::Box::horizontal();
  header.set_padding(kPadX, 4.0F, kPadX, 4.0F);
  header.set_spacing(6.0F);
  title_ = make_painted(ctx_, [this](ui::Painter& p, float, float h, const ThemeTokens& t) {
    const std::string text = state_.document.empty() ? std::string{"LVS"} : "LVS · " + state_.document;
    p.text_centered_y(TextRole::body_strong, 0.0F, h / 2.0F, text, t.text_primary);
  });
  title_->set_size(-1.0F, kTitleHeight);
  title_->set_role(ui::Role::heading);
  header.add(*title_, 1.0F);
  auto clear = make_button("Clear highlights", std::string{kLvsProbeClearCommand}, [this] { return state_.probed; },
                           [this] {
                             if (actions_.clear) actions_.clear();
                           });
  header.add_centered(*clear);
  painted_.push_back(std::move(clear));
  auto close = make_button("✕", "Close the LVS results (Escape)", [] { return true; }, [this] {
    if (actions_.close) actions_.close();
  });
  close->set_accessible_name("Close the LVS results");
  header.add_centered(*close);
  painted_.push_back(std::move(close));
  column_.add(header);

  summary_ = make_painted(ctx_, [this](ui::Painter& p, float, float h, const ThemeTokens& t) {
    p.text_centered_y(TextRole::small, kPadX, h / 2.0F, browser_.summary(), status_text_color(t, browser_.summary_kind()));
  });
  summary_->set_size(-1.0F, kLineHeight);
  summary_->set_role(ui::Role::text);
  column_.add(*summary_);

  notice_ = make_painted(ctx_, [this](ui::Painter& p, float w, float, const ThemeTokens& t) {
    const auto n = lvs_browser_notice(state_.browser, state_.document);
    if (!n) return;
    p.text(TextRole::body_strong, kPadX, 8.0F, std::string(status_glyph(n->kind)) + " " + n->title,
           status_text_color(t, n->kind));
    const auto measure = [&p](std::string_view s) { return p.text_width(TextRole::small, s); };
    float y = 30.0F;
    for (const std::string& line : wrap_to_width(n->text, w - 2.0F * kPadX, measure)) {
      p.text(TextRole::small, kPadX, y, line, t.text_secondary);
      y += p.line_height(TextRole::small) + 2.0F;
    }
  });
  notice_->set_size(-1.0F, kNoticeHeight);
  notice_->set_role(ui::Role::text);
  column_.add(*notice_);
}

void LvsPanel::build_body() {
  table_ = ui::Table::create();
  table_->add_column("Pair / object", 200.0F, 1.0F, false);
  table_->add_column("Status", 110.0F, 0.0F, false);
  table_->add_column("Detail", 120.0F, 0.0F, false);
  table_->set_ellipsize(true);  // long pair names and details end in "…" (1440 px window)
  table_->set_accessible_name("LVS pairs in queue order");
  table_->on_select([this](int row) { on_row_selected(row); });
  table_->on_activate([this](int row) { on_row_activated(row); });
  log_ = ui::Table::create();
  log_->add_column("comp.out", 400.0F, 1.0F, false);
  log_->set_header_visible(false);
  log_->set_font(ctx_.runtime.mono_font());
  log_->set_accessible_name("comp.out, the raw LVS log");
  tabs_.add(*table_, "Pairs");
  tabs_.add(*log_, "comp.out");
  column_.add(tabs_, 1.0F);
}

void LvsPanel::reset_rows() {
  table_->set_rows(static_cast<int>(browser_.row_count()),
                   [this](int row, int column) { return browser_.cell_text(static_cast<std::size_t>(row), column); });
  log_lines_ = split_lines(browser_.model().comp_out);
  log_->set_rows(static_cast<int>(log_lines_.size()), [this](int row, int) {
    return static_cast<std::size_t>(row) < log_lines_.size() ? log_lines_[static_cast<std::size_t>(row)]
                                                             : std::string{};
  });
}

void LvsPanel::on_row_selected(int row) {
  const auto index = static_cast<std::size_t>(row);
  // lvs-command "Cross-probing": selecting an object row highlights it.
  if (browser_.object(index) && actions_.probe) actions_.probe(index);
}

void LvsPanel::on_row_activated(int row) {
  if (browser_.toggle(static_cast<std::size_t>(row))) {
    reset_rows();
    table_->set_selected(row);
    return;
  }
  on_row_selected(row);
}

void LvsPanel::refresh(const LvsPanelState& state, bool rows_changed) {
  state_ = state;
  notice_->set_visible(lvs_browser_notice(state_.browser, state_.document).has_value());
  summary_->set_accessible_name(browser_.summary());
  if (rows_changed) reset_rows();
  background_.set_fill(ctx_.tokens().surface1);
  for (auto& w : painted_) w->invalidate();
  for (ui::Painted* w : {title_.get(), summary_.get(), notice_.get()}) w->invalidate();
}

}  // namespace hefesto::shell

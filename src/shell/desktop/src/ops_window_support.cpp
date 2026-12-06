// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared parts of the m13-operations windows (ops_window_support.hpp).
// Owner: SHELL.

#include "ops_window_support.hpp"

#include <utility>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::shell::operations {

namespace {

void append_line(std::string& text, std::string_view line) {
  if (line.empty()) return;
  if (!text.empty()) text += '\n';
  text += line;
}

}  // namespace

std::string command_output(const cmd::CommandResult& result) {
  std::string text = result.value.to_string();
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.severity == diag::Severity::info) append_line(text, d.text);
  }
  return text;
}

std::string command_errors(const cmd::CommandResult& result) {
  std::string text;
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.severity != diag::Severity::error && d.severity != diag::Severity::warning) continue;
    std::string line{diag::severity_name(d.severity)};
    line += ": ";
    if (!d.code.empty()) line += d.code + ": ";
    append_line(text, line + d.text);
  }
  return text;
}

OpsWindow::~OpsWindow() {
  if (window_) window_->destroy();
}

bool OpsWindow::open(std::string_view title, int width, int height, std::function<void()> on_close) {
  if (window_) {
    window_->focus();
    return false;
  }
  close_requested_ = false;
  window_ = std::make_unique<ui::Window>(title, width, height);
  window_->set_clear_color(ctx_.tokens().surface1);
  window_->on_close_request(std::move(on_close));
  if (!ctx_.opened(*window_)) window_->set_topmost(true);  // owned by the main window where possible
  return true;
}

bool OpsWindow::sync() {
  if (!close_requested_ || !window_) return false;
  close_requested_ = false;
  const ui::WidgetId closed = window_->id();
  window_->destroy();
  window_.reset();
  ctx_.closed(closed);  // the layout window gets the keyboard back
  return true;
}

ui::Label body_label(const ScreenContext& ctx, std::string_view text) {
  ui::Label label = ui::Label::create(text);
  label.set_wrap(true);
  label.set_font_size(12.0F);
  label.set_color(ctx.tokens().text_secondary);
  return label;
}

ui::Label caption_label(const ScreenContext& ctx, std::string_view text) {
  ui::Label label = ui::Label::create(text);
  label.set_font_size(11.0F);
  label.set_color(ctx.tokens().text_tertiary);
  return label;
}

ui::Box button_row() {
  ui::Box row = ui::Box::horizontal();
  row.set_spacing(8.0F);
  return row;
}

}  // namespace hefesto::shell::operations

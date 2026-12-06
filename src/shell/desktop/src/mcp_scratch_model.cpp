// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The scratch review's model (mcp_scratch_model.hpp). Owner: SHELL.

#include "hefesto/shell/mcp_scratch_model.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

namespace hefesto::shell::mcp {

namespace {

std::string microns(db::Coord v, double scale) {
  std::array<char, 40> buf{};
  std::snprintf(buf.data(), buf.size(), "%.3f", static_cast<double>(v) * scale);
  return std::string{buf.data()};
}

std::string cells_text(std::size_t n) { return std::to_string(n) + (n == 1 ? " cell" : " cells"); }

}  // namespace

std::string bbox_text(const db::Rect& r, double microns_per_unit) {
  return microns(r.x0, microns_per_unit) + " " + microns(r.y0, microns_per_unit) + " " +
         microns(r.x1, microns_per_unit) + " " + microns(r.y1, microns_per_unit) + " µm";
}

McpScratchModel::McpScratchModel(McpScratchPort* port, double microns_per_unit)
    : port_(port), microns_per_unit_(microns_per_unit) {
  refresh();
}

void McpScratchModel::refresh() {
  cells_ = port_ != nullptr && !discarded_ ? port_->changed_cells() : std::vector<ScratchCell>{};
  std::erase_if(unchecked_, [this](const std::string& name) {
    return std::none_of(cells_.begin(), cells_.end(), [&name](const ScratchCell& c) { return c.name == name; });
  });
  const bool selection_gone =
      selected_ && std::none_of(cells_.begin(), cells_.end(), [this](const ScratchCell& c) { return c.name == *selected_; });
  if (selection_gone) selected_.reset();
}

void McpScratchModel::select(std::size_t row) {
  if (row < cells_.size()) selected_ = cells_[row].name;
}

void McpScratchModel::set_checked(std::size_t row, bool checked) {
  if (row >= cells_.size()) return;
  if (checked) {
    unchecked_.erase(cells_[row].name);
  } else {
    unchecked_.insert(cells_[row].name);
  }
}

std::vector<std::string> McpScratchModel::checked_cells() const {
  std::vector<std::string> out;
  for (const ScratchCell& c : cells_) {
    if (!unchecked_.contains(c.name)) out.push_back(c.name);
  }
  return out;
}

void McpScratchModel::fill_rows(ScratchReviewView& v) const {
  for (const ScratchCell& c : cells_) {
    const bool selected = selected_ == c.name;
    v.rows.push_back(ScratchRow{c.name, c.change == ScratchChange::created ? "new" : "modified",
                                bbox_text(c.scratch_bbox, microns_per_unit_), !unchecked_.contains(c.name), selected});
    if (selected) {
      v.side_by_side = ScratchSideBySide{c.layout_bbox ? "Your layout · " + c.name : "Not in your layout",
                                         "Scratch · " + c.name, c.layout_bbox, c.scratch_bbox};
    }
  }
}

ScratchReviewView McpScratchModel::view() const {
  ScratchReviewView v;
  v.title = "Scratch session" + (port_ != nullptr ? " · " + port_->client() : std::string{});
  fill_rows(v);
  const std::size_t n = checked_cells().size();
  v.apply_label = "Apply " + cells_text(n) + " to my layout";
  v.can_apply = n > 0;
  v.can_discard = port_ != nullptr && !discarded_;
  v.message = message_;
  if (cells_.empty()) v.empty_text = port_ == nullptr || discarded_ ? "No scratch session." : "No cells changed yet.";
  return v;
}

diag::Status McpScratchModel::apply() {
  if (port_ == nullptr || discarded_) return diag::Done{};
  std::vector<std::string> cells = checked_cells();
  if (cells.empty()) return diag::Done{};
  if (cells.size() == cells_.size()) cells.clear();  // all changed cells
  auto applied = port_->apply(cells);
  if (!applied.ok()) {
    message_ = "■ " + applied.error().code + " " + applied.error().text;
    return applied.error();
  }
  message_ = "Applied " + cells_text(applied.value().cells.size()) + " as one undo step: " + applied.value().undo_step;
  refresh();
  return diag::Done{};
}

void McpScratchModel::discard() {
  if (port_ == nullptr || discarded_) return;
  port_->discard();
  discarded_ = true;
  message_ = "Scratch session discarded; your layout is unchanged.";
  refresh();
}

}  // namespace hefesto::shell::mcp

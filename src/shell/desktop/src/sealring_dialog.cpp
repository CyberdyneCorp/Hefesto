// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Seal Ring dialog (sealring_dialog.hpp). Owner: SHELL.

#include "sealring_dialog.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"

namespace hefesto::shell {

namespace sr = tapeout::sealring;

namespace {

constexpr int kDialogWidth = 560;
constexpr int kDialogHeight = 640;
constexpr float kPad = 16.0F;
constexpr float kKeyWidth = 96.0F;
constexpr float kTextSize = 12.0F;
constexpr float kMonoWidth = 110.0F;
constexpr float kPreviewHeight = 200.0F;

ui::Box row_box() {
  ui::Box row = ui::Box::horizontal();
  row.set_spacing(8.0F);
  return row;
}

std::optional<sr::Decimal> microns(double value_nm) {
  if (!(value_nm > 0)) {
    return std::nullopt;
  }
  return sr::Decimal{static_cast<std::int64_t>(std::llround(value_nm * 1000.0))};
}

void set_error(std::optional<ui::Label>& label, const std::optional<SealRingFieldError>& error) {
  label->set_visible(error.has_value());
  if (error) {
    label->set_text(error->code + ": " + error->text +
                    (error->nearest ? " (nearest valid size " + *error->nearest + ")" : std::string{}));
  }
}

}  // namespace

SealRingDialogInput seal_ring_input(const editor::EditorState& editor) {
  SealRingDialogInput in;
  if (editor.technology) {
    in.recipes = sr::recipes_for(*editor.technology);
  }
  in.policy = sr::program_seal_policy(editor);
  if (editor.edit_cell != nullptr && editor.technology) {
    const db::Rect b = sr::place::chip_boundary(*editor.edit_cell);
    const double nm = sr::place::nm_per_unit(editor);
    in.boundary_width = microns(static_cast<double>(b.width()) * nm);
    in.boundary_height = microns(static_cast<double>(b.height()) * nm);
  }
  return in;
}

SealRingDialog::SealRingDialog(ScreenContext& ctx, Run run) : ctx_(ctx), run_(std::move(run)) {}

SealRingDialog::~SealRingDialog() {
  if (window_) window_->destroy();
}

void SealRingDialog::open() {
  if (!window_) {
    model_.emplace(seal_ring_input(ctx_.editor()));
    shown_.reset();
    status_.clear();
    build();
    refresh_fields();
    edited();
  }
  update();
}

void SealRingDialog::request_close() {
  close_requested_ = true;
}

void SealRingDialog::sync() {
  if (window_ && model_) {
    std::optional<sr::RingGeometry> finished;
    {
      const std::lock_guard lock{preview_->mutex};
      if (preview_->done == model_->edits() && preview_->geometry) finished = std::move(preview_->geometry);
      preview_->geometry.reset();
    }
    if (finished) {
      shown_ = std::move(finished);
      stale_ = false;
      update();
    }
  }
  if (!close_requested_) return;
  close_requested_ = false;
  if (window_) {
    const ui::WidgetId closed = window_->id();
    window_->destroy();
    ctx_.closed(closed);
  }
  window_.reset();
  recipe_buttons_.clear();
  labels_.clear();
}

ui::Label SealRingDialog::row_key(std::string_view text) const {
  ui::Label key = ui::Label::create(text);
  key.set_size(kKeyWidth, -1.0F);
  key.set_font_size(kTextSize);
  key.set_color(ctx_.tokens().text_tertiary);
  return key;
}

ui::Label SealRingDialog::note() const {
  ui::Label label = ui::Label::create({});
  label.set_wrap(true);
  label.set_font_size(11.0F);
  label.set_color(ctx_.tokens().danger_text);
  label.set_visible(false);
  return label;
}

void SealRingDialog::build() {
  window_ = std::make_unique<ui::Window>("Seal Ring", kDialogWidth, kDialogHeight);
  window_->set_min_size(480, 560);
  window_->set_clear_color(ctx_.tokens().surface1);
  window_->on_close_request([this] { request_close(); });
  if (!ctx_.opened(*window_)) window_->set_topmost(true);
  ui::Box column = ui::Box::vertical();
  column.set_padding(kPad, kPad, kPad, kPad);
  column.set_spacing(10.0F);
  add_recipe_row(column);
  add_size_rows(column);
  add_option_rows(column);
  add_folder_row(column);
  add_preview(column);
  add_buttons(column);
  column.set_accessible_name("Seal Ring");
  window_->set_content(column);
}

void SealRingDialog::add_recipe_row(ui::Box& column) {
  ui::Box row = row_box();
  row.add_centered(row_key("Recipe"));
  for (std::size_t i = 0; i < model_->recipes().size(); ++i) {
    auto button = ui::Button::create(model_->recipes()[i].name, false);
    button->set_accessible_name("Recipe " + model_->recipes()[i].name);
    button->on_click([this, i] {
      model_->set_recipe(i);
      edited();
    });
    row.add(*button);
    recipe_buttons_.push_back(std::move(button));
  }
  if (model_->recipes().empty()) {
    labels_.push_back(ui::Label::create("The loaded technology has no seal ring recipe."));
    row.add_centered(labels_.back());
  }
  column.add(row);
  program_.emplace(note());
  column.add(*program_);
}

void SealRingDialog::add_size_rows(ui::Box& column) {
  const auto size_row = [this, &column](std::string_view key, std::unique_ptr<ui::TextInput>& input,
                                        std::optional<ui::Label>& error, std::string_view name,
                                        void (SealRingDialogModel::*set)(std::string)) {
    ui::Box row = row_box();
    row.add_centered(row_key(key));
    input = ui::TextInput::create("µm");
    input->set_font(ctx_.runtime.mono_font());
    input->set_size(kMonoWidth, -1.0F);
    input->set_accessible_name(name);
    input->on_change([this, set](std::string text) {
      ((*model_).*set)(std::move(text));
      edited();
    });
    row.add(*input);
    labels_.push_back(ui::Label::create("µm"));
    row.add_centered(labels_.back());
    column.add(row);
    error.emplace(note());
    column.add(*error);
  };
  size_row("Width", width_, width_error_, "Width in micrometres", &SealRingDialogModel::set_width);
  size_row("Height", height_, height_error_, "Height in micrometres", &SealRingDialogModel::set_height);
  ui::Box row = row_box();
  row.add_centered(row_key({}));
  boundary_ = ui::Button::create("Use chip boundary", false);
  boundary_->on_click([this] {
    model_->use_chip_boundary();
    refresh_fields();
    edited();
  });
  nearest_ = ui::Button::create("Use nearest valid size", false);
  nearest_->on_click([this] {
    model_->accept_nearest_width();
    model_->accept_nearest_height();
    refresh_fields();
    edited();
  });
  row.add(*boundary_);
  row.add(*nearest_);
  column.add(row);
}

void SealRingDialog::add_option_rows(ui::Box& column) {
  outer_row_.emplace(row_box());
  outer_row_->add_centered(row_key({}));
  outer_ = ui::CheckBox::create("Sizes are the ring's outer edge (-outer)");
  outer_->on_toggle([this](bool on) {
    model_->set_outer(on);
    edited();
  });
  outer_row_->add(*outer_);
  column.add(*outer_row_);
  separation_row_.emplace(row_box());
  separation_row_->add_centered(row_key("Separation"));
  separation_ = ui::TextInput::create("0");
  separation_->set_font(ctx_.runtime.mono_font());
  separation_->set_size(kMonoWidth, -1.0F);
  separation_->set_accessible_name("Extra separation in micrometres");
  separation_->on_change([this](std::string text) {
    model_->set_separation(std::move(text));
    edited();
  });
  separation_row_->add(*separation_);
  column.add(*separation_row_);
  separation_error_.emplace(note());
  column.add(*separation_error_);
  magic_row_.emplace(row_box());
  magic_row_->add_centered(row_key({}));
  magic_ = ui::CheckBox::create("Magic cell assembly (-magic)");
  magic_->set_tooltip("generate_seal.py's sealring_complete instead of the PCell ring (Q-TAPEOUT-13)");
  magic_->on_toggle([this](bool on) {
    model_->set_magic(on);
    edited();
  });
  magic_row_->add(*magic_);
  column.add(*magic_row_);
  ui::Box wrap = row_box();
  wrap.add_centered(row_key({}));
  wrap_ = ui::CheckBox::create("Wrap chip after generating");
  wrap_->on_toggle([this](bool on) {
    model_->set_wrap(on);
    refresh_fields();
    edited();
  });
  wrap.add(*wrap_);
  column.add(wrap);
}

void SealRingDialog::add_folder_row(ui::Box& column) {
  ui::Box row = row_box();
  row.add_centered(row_key("Folder"));
  folder_ = ui::TextInput::create("The working folder");
  folder_->set_font(ctx_.runtime.mono_font());
  folder_->set_accessible_name("Output folder");
  folder_->on_change([this](std::string text) {
    model_->set_folder(std::move(text));
    edited();
  });
  row.add(*folder_, 1.0F);
  column.add(row);
}

void SealRingDialog::add_preview(ui::Box& column) {
  canvas_ = ui::Painted::create(ctx_.runtime, [this](ui::Painter& p, float w, float h) { paint_preview(p, w, h); });
  canvas_->set_size(-1.0F, kPreviewHeight);
  canvas_->set_accessible_name("Seal ring preview");
  column.add(*canvas_, 1.0F);
}

void SealRingDialog::add_buttons(ui::Box& column) {
  status_label_.emplace(ui::Label::create({}));
  status_label_->set_wrap(true);
  status_label_->set_font_size(11.0F);
  column.add(*status_label_);
  ui::Box row = row_box();
  labels_.push_back(ui::Label::create({}));
  row.add(labels_.back(), 1.0F);
  close_ = ui::Button::create("Close", false);
  close_->on_click([this] { request_close(); });
  generate_ = ui::Button::create("Generate", true);
  generate_->on_click([this] { generate(); });
  row.add(*close_);
  row.add(*generate_);
  column.add(row);
}

void SealRingDialog::edited() {
  confirm_replace_ = false;
  stale_ = true;
  std::optional<SealRingPreviewJob> job = model_->start_preview();
  if (job) {
    // Off the UI thread; the next edit cancels it (its token) and a result
    // for an older edit is dropped in sync().
    const std::uint64_t edit = model_->edits();
    ctx_.core.services().tasks.submit([job = std::move(*job), preview = preview_, edit] {
      auto geometry = job.run();
      if (!geometry) return;
      const std::lock_guard lock{preview->mutex};
      preview->geometry = std::move(geometry).value();
      preview->done = edit;
    });
  }
  update();
}

void SealRingDialog::generate() {
  const std::vector<platform::Path> existing = model_->existing_outputs(ctx_.core.files());
  if (!existing.empty() && !confirm_replace_) {
    confirm_replace_ = true;  // "Replace?": the next Generate adds -force
    status_ = existing.front().generic_string() + " exists. Generate again to replace the outputs (-force).";
    update();
    return;
  }
  const std::string line = model_->command_line(confirm_replace_);
  confirm_replace_ = false;
  if (line.empty()) return;
  status_ = "Running " + line + " …";
  update();
  const cmd::CommandResult result = run_(line);
  status_ = result.ok() ? line + " → " + result.value.to_string() : line + " failed";
  update();
}

void SealRingDialog::refresh_fields() {
  // Only when the model changed a field itself (open, chip boundary, nearest
  // size): typing keeps the input's own text and cursor.
  width_->set_text(model_->width());
  height_->set_text(model_->height());
  separation_->set_text(model_->separation());
  folder_->set_text(model_->folder());
}

void SealRingDialog::update() {
  if (!window_ || !model_) return;
  const SealRingDialogModel& m = *model_;
  for (std::size_t i = 0; i < recipe_buttons_.size(); ++i) recipe_buttons_[i]->set_primary(i == m.recipe_index());
  width_->set_enabled(m.sizes_editable());
  height_->set_enabled(m.sizes_editable());
  outer_->set_checked(m.outer());
  magic_->set_checked(m.magic());
  wrap_->set_checked(m.wrap());
  outer_row_->set_visible(m.outer_applies());
  separation_row_->set_visible(m.separation_applies());
  magic_row_->set_visible(m.magic_applies());
  boundary_->set_enabled(m.boundary_available());
  set_error(width_error_, m.width_error());
  set_error(height_error_, m.height_error());
  set_error(separation_error_, m.separation_error());
  nearest_->set_visible((m.width_error() && m.width_error()->nearest) || (m.height_error() && m.height_error()->nearest));
  program_->set_visible(!m.generation_offered());
  program_->set_text(m.program_statement());
  generate_->set_visible(m.generation_offered());
  generate_->set_enabled(m.generate_enabled());
  status_label_->set_text(status_.empty() ? m.command_line() : status_);
}

void SealRingDialog::paint_preview(ui::Painter& p, float width, float height) const {
  const ThemeTokens& t = ctx_.tokens();
  p.fill(0.0F, 0.0F, width, height, 6.0F, t.surface0);
  if (!shown_ || shown_->outer.is_null()) {
    p.text_centered_y(TextRole::body, 12.0F, height / 2.0F, "Enter a valid size to see the ring", t.text_tertiary);
    return;
  }
  const sr::RingGeometry& g = *shown_;
  const float margin = 16.0F;
  const float scale = std::min((width - (2 * margin)) / static_cast<float>(g.outer.width()),
                               (height - (2 * margin)) / static_cast<float>(g.outer.height()));
  const auto x = [&](db::Coord v) { return margin + (static_cast<float>(v - g.outer.x0) * scale); };
  const auto y = [&](db::Coord v) { return height - margin - (static_cast<float>(v - g.outer.y0) * scale); };
  const auto rect = [&](const db::Rect& r, const Rgba& c, bool filled) {
    const float w = static_cast<float>(r.width()) * scale;
    const float h = static_cast<float>(r.height()) * scale;
    if (filled) {
      p.fill(x(r.x0), y(r.y1), w, h, 0.0F, c);
    } else {
      p.stroke(x(r.x0), y(r.y1), w, h, 0.0F, 1.0F, c);
    }
  };
  const Rgba ring = stale_ ? t.text_tertiary : t.accent;
  rect(g.outer, ring, true);
  rect(g.inner, t.surface0, true);
  for (const db::Rect& corner : g.preview_outline) rect(corner, t.accent_soft, false);
  rect(g.inner, t.border, false);
  p.text(TextRole::meta, 8.0F, 6.0F, stale_ ? "Updating…" : "Ring outline over the chip area", t.text_tertiary);
}

}  // namespace hefesto::shell

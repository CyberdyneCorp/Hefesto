// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "plot_export_dialog.hpp"

#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/ui/state.hpp"

namespace hefesto::shell {

namespace {

constexpr int kDialogWidth = 520;
constexpr int kDialogHeight = 520;
constexpr float kPad = 16.0F;
constexpr float kKeyWidth = 80.0F;
constexpr float kTextSize = 12.0F;
constexpr float kMonoWidth = 90.0F;

ui::Box row_box() {
  ui::Box row = ui::Box::horizontal();
  row.set_spacing(8.0F);
  return row;
}

}  // namespace

PlotExportDialog::PlotExportDialog(ScreenContext& ctx, Run run, Pump pump)
    : ctx_(ctx),
      run_(std::move(run)),
      jobs_(::hefesto::ui::state(ctx.editor()).interrupt_pending, &ctx.core.dispatcher()) {
  jobs_.set_pump(std::move(pump));
}

PlotExportDialog::~PlotExportDialog() {
  if (window_) window_->destroy();
}

void PlotExportDialog::open() {
  input_ = export_input(ctx_.editor());
  if (!window_) {
    form_ = PlotExportForm{};
    form_.area = input_.box ? ExportArea::box : ExportArea::cell;
    build();
  }
  update();
}

void PlotExportDialog::request_close() {
  // Closing during an export stops it; the dialog closes once it ended.
  close_requested_ = true;
  if (job_.stop(jobs_)) update();
}

void PlotExportDialog::sync() {
  if (!close_requested_ || job_.running()) return;
  close_requested_ = false;
  if (window_) {
    const ui::WidgetId closed = window_->id();
    window_->destroy();
    ctx_.closed(closed);  // the layout window gets the keyboard back
  }
  window_.reset();
  format_buttons_.clear();
  labels_.clear();
}

ui::Label PlotExportDialog::row_key(std::string_view text) const {
  ui::Label key = ui::Label::create(text);
  key.set_size(kKeyWidth, -1.0F);
  key.set_font_size(kTextSize);
  key.set_color(ctx_.tokens().text_tertiary);
  return key;
}

void PlotExportDialog::build() {
  window_ = std::make_unique<ui::Window>("Export Image", kDialogWidth, kDialogHeight);
  window_->set_min_size(440, 420);
  window_->set_clear_color(ctx_.tokens().surface1);
  window_->on_close_request([this] { request_close(); });
  if (!ctx_.opened(*window_)) window_->set_topmost(true);  // owned by the main window where possible
  ui::Box column = ui::Box::vertical();
  column.set_padding(kPad, kPad, kPad, kPad);
  column.set_spacing(10.0F);
  add_format_row(column);
  add_area_rows(column);
  add_size_rows(column);
  add_file_rows(column);
  add_progress_and_buttons(column);
  column.set_accessible_name("Export Image");
  window_->set_content(column);
}

void PlotExportDialog::add_format_row(ui::Box& column) {
  ui::Box row = row_box();
  row.add_centered(row_key("Format"));
  for (std::size_t i = 0; i < std::size(kExportFormatLabels); ++i) {
    auto button = ui::Button::create(kExportFormatLabels[i], false);
    button->set_accessible_name(std::string{"Format "} + std::string{kExportFormatLabels[i]});
    button->on_click([this, i] {
      form_ = with_format(form_, static_cast<ExportFormat>(i));
      update();
    });
    row.add(*button);
    format_buttons_.push_back(std::move(button));
  }
  column.add(row);
}

void PlotExportDialog::add_area_rows(ui::Box& column) {
  ui::Box area = row_box();
  area.add_centered(row_key("Area"));
  box_button_ = ui::Button::create("Box", false);
  box_button_->on_click([this] {
    form_.area = ExportArea::box;
    update();
  });
  cell_button_ = ui::Button::create("Cell", false);
  cell_button_->on_click([this] {
    form_.area = ExportArea::cell;
    update();
  });
  area.add(*box_button_);
  area.add(*cell_button_);
  column.add(area);
  ui::Box layers = row_box();
  layers.add_centered(row_key("Layers"));
  layers_ = ui::TextInput::create("Visible layers");
  layers_->set_font(ctx_.runtime.mono_font());
  layers_->set_accessible_name("Layers (empty: the layers visible in the window)");
  layers_->set_tooltip("Default: the layers visible in the window");
  layers_->on_change([this](std::string text) {
    form_.layers = std::move(text);
    update();
  });
  layers.add(*layers_, 1.0F);
  column.add(layers);
  whole_window_.emplace(ui::Label::create(kWholeWindowNote));
  whole_window_->set_font_size(11.0F);
  whole_window_->set_color(ctx_.tokens().text_tertiary);
  column.add(*whole_window_);
}

void PlotExportDialog::add_size_rows(ui::Box& column) {
  width_row_.emplace(row_box());
  width_row_->add_centered(row_key("Width"));
  width_ = ui::TextInput::create(std::to_string(kDefaultPnmWidth));
  width_->set_font(ctx_.runtime.mono_font());
  width_->set_size(kMonoWidth, -1.0F);
  width_->set_accessible_name("PNM width in pixels");
  width_->on_change([this](std::string text) {
    form_.pnm_width = std::move(text);
    update();
  });
  width_row_->add(*width_);
  labels_.push_back(ui::Label::create("Pixels across the area"));
  labels_.back().set_font_size(11.0F);
  width_row_->add_centered(labels_.back());
  column.add(*width_row_);

  size_row_.emplace(row_box());
  size_row_->add_centered(row_key("Size"));
  png_width_ = ui::TextInput::create("W");
  png_height_ = ui::TextInput::create("H");
  for (ui::TextInput* input : {png_width_.get(), png_height_.get()}) {
    input->set_font(ctx_.runtime.mono_font());
    input->set_size(kMonoWidth, -1.0F);
  }
  png_width_->set_accessible_name("PNG width in pixels");
  png_height_->set_accessible_name("PNG height in pixels");
  png_width_->on_change([this](std::string text) {
    form_.png_width = std::move(text);
    update();
  });
  png_height_->on_change([this](std::string text) {
    form_.png_height = std::move(text);
    update();
  });
  size_row_->add(*png_width_);
  labels_.push_back(ui::Label::create("×"));
  size_row_->add_centered(labels_.back());
  size_row_->add(*png_height_);
  size_text_.emplace(ui::Label::create({}));
  size_text_->set_font_size(11.0F);
  size_row_->add_centered(*size_text_);
  column.add(*size_row_);
  size_note_.emplace(ui::Label::create({}));
  size_note_->set_font_size(11.0F);
  size_note_->set_color(ctx_.tokens().text_tertiary);
  column.add(*size_note_);
  note_.emplace(ui::Label::create(kPngTextNote));
  note_->set_wrap(true);
  note_->set_font_size(11.0F);
  column.add(*note_);
}

void PlotExportDialog::add_file_rows(ui::Box& column) {
  ui::Box file = row_box();
  file.add_centered(row_key("File"));
  file_ = ui::TextInput::create({});
  file_->set_font(ctx_.runtime.mono_font());
  file_->set_accessible_name("Output file");
  file_->on_change([this](std::string text) {
    form_.file = std::move(text);
    update();
  });
  file.add(*file_, 1.0F);
  choose_ = ui::Button::create("Choose…", false);
  choose_->on_click([this] { choose_file(); });
  file.add(*choose_);
  column.add(file);
  ui::Box command = row_box();
  command.add_centered(row_key("Command"));
  command_.emplace(ui::Label::create({}));
  command_->set_font(ctx_.runtime.mono_font());
  command_->set_font_size(kTextSize);
  command_->set_selectable(true);
  command_->set_wrap(true);
  command.add(*command_, 1.0F);
  column.add(command);
  error_.emplace(ui::Label::create({}));
  error_->set_wrap(true);
  error_->set_font_size(kTextSize);
  column.add(*error_);
}

void PlotExportDialog::add_progress_and_buttons(ui::Box& column) {
  // Board tile 5: the running card with Cancel (the interrupt token).
  progress_row_.emplace(row_box());
  progress_.emplace(ui::Label::create({}));
  progress_->set_font_size(kTextSize);
  progress_row_->add(*progress_, 1.0F);
  stop_ = ui::Button::create("Cancel", false);
  stop_->set_accessible_name("Cancel the export");
  stop_->on_click([this] {
    if (job_.stop(jobs_)) update();
  });
  progress_row_->add(*stop_);
  column.add(*progress_row_);
  ui::Box spacer = ui::Box::vertical();
  column.add(spacer, 1.0F);
  ui::Box buttons = row_box();
  ui::Box fill = ui::Box::horizontal();
  buttons.add(fill, 1.0F);
  cancel_ = ui::Button::create("Cancel", false);
  cancel_->on_click([this] { request_close(); });
  export_ = ui::Button::create("Export", true);
  export_->on_click([this] { export_now(); });
  buttons.add(*cancel_);
  buttons.add(*export_);
  column.add(buttons);
}

void PlotExportDialog::update() {
  if (!window_) return;
  const PlotExportView view = plot_export_view(input_, form_);
  for (std::size_t i = 0; i < format_buttons_.size(); ++i) {
    format_buttons_[i]->set_primary(static_cast<int>(i) == view.format);
  }
  box_button_->set_primary(view.area == ExportArea::box);
  cell_button_->set_primary(view.area == ExportArea::cell);
  box_button_->set_enabled(view.area_enabled && view.box_available);
  cell_button_->set_enabled(view.area_enabled);
  box_button_->set_tooltip(view.box_text);
  cell_button_->set_tooltip(view.cell_text);
  layers_->set_enabled(view.layers_enabled);
  whole_window_->set_visible(!view.whole_window_note.empty());
  width_row_->set_visible(view.width_shown);
  size_row_->set_visible(view.size_shown);
  size_text_->set_text(view.size_text);
  size_note_->set_text(view.size_note);
  size_note_->set_visible(view.size_shown);
  note_->set_visible(!view.note.empty());
  if (form_.file.empty()) file_->set_text(view.file);
  command_->set_text(view.command.empty() ? std::string{} : (view.command.starts_with("#") ? "" : "% ") + view.command);
  const std::string& message = view.error.empty() ? status_ : view.error;
  error_->set_text(message);
  error_->set_color(message.starts_with("●") ? ctx_.tokens().success_text : ctx_.tokens().danger_text);
  error_->set_visible(!message.empty());
  progress_row_->set_visible(job_.running());
  progress_->set_text(job_.title() + (job_.cancel_requested() ? " · Stopping…" : " · Running"));
  // A PNG export is one step (D16): it is not stopped midway.
  const std::optional<PlotRouteJobState> running = jobs_.state();
  stop_->set_enabled(running && running->kind != PlotRouteJobKind::export_png && !job_.cancel_requested());
  export_->set_enabled(view.can_export && !job_.running() && !PlotRouteJobHost::any_busy());
}

void PlotExportDialog::choose_file() {
  ui::FileDialogOptions options;
  options.save = true;
  options.title = "Export Image";
  options.file_name = export_file(input_, form_);
  const std::string ext{export_extension(form_.format)};
  options.filters = {{std::string{kExportFormatLabels[static_cast<int>(form_.format)]}, "*" + ext}};
  options.default_extension = ext.substr(1);
  if (const std::optional<std::string> path = ui::file_dialog(window_->id(), options)) {
    form_.file = *path;
    file_->set_text(*path);
    update();
  }
}

cmd::CommandResult PlotExportDialog::export_png(const PngExport& png) {
  // The scene is read on the command thread; the file is written on a
  // worker while frames are drawn (design D16).
  const diag::Outcome<WindowPng> prepared =
      window_png(ctx_.editor(), png.width, png.height, ctx_.core.project().compat.magic_compat);
  if (!prepared.ok()) return cmd::CommandResult::failure(prepared.error());
  return jobs_.run_on_worker([&prepared, &png] {
    const diag::Status written = write_window_png(prepared.value(), png.file);
    return written.ok() ? cmd::CommandResult::success() : cmd::CommandResult::failure(written.error());
  });
}

void PlotExportDialog::export_now() {
  input_ = export_input(ctx_.editor());
  const diag::Outcome<PlotExportPlan> plan = plot_export_plan(input_, form_);
  if (!plan.ok() || job_.running() || PlotRouteJobHost::any_busy()) {
    update();
    return;
  }
  const PlotExportPlan& p = plan.value();
  const std::string file = p.png ? p.png->file : export_file(input_, form_);
  job_.begin(file);
  update();
  const PlotRouteJobKind kind = p.png ? PlotRouteJobKind::export_png : PlotRouteJobKind::export_plot;
  const cmd::CommandResult result = jobs_.run(kind, file, [this, &p] {
    update();  // the running card, with Stop for a plot
    return p.png ? export_png(*p.png) : run_export_lines(p.lines, jobs_, run_);
  });
  status_ = job_.finish(result);
  if (p.png && ctx_.echo) ctx_.echo(p.comment, status_);
  if (result.ok()) close_requested_ = true;
  update();
}

}  // namespace hefesto::shell

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "hefesto/shell/plot_export_model.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <utility>

#include "hefesto/display/export/export.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/editor/coordinate_units.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/plot/io/atomic_file.hpp"
#include "hefesto/shell/drc_models.hpp"
#include "hefesto/ui/diag_codes.hpp"
#include "hefesto/view/window.hpp"

namespace hefesto::shell {

namespace {

constexpr std::string_view kUsageCode = "PLOT-CMD-001";
constexpr std::string_view kNoWindowCode = "PLOT-CMD-002";
constexpr std::string_view kPnmSizeCode = "PLOT-PNM-003";

bool plots_area(ExportFormat format) noexcept {
  return format == ExportFormat::postscript || format == ExportFormat::pnm;
}

/// A whole number typed in a field; nullopt for anything else.
std::optional<long long> whole_number(std::string_view text) {
  while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
  while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
  long long value = 0;
  const char* end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(text.data(), end, value);
  if (text.empty() || ec != std::errc{} || ptr != end) return std::nullopt;
  return value;
}

std::string number_text(double value) {
  std::array<char, 32> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%g", value);
  return buffer.data();
}

std::string box_text(const db::Rect& box, double lambda_per_internal) {
  const auto l = [lambda_per_internal](db::Coord c) { return number_text(static_cast<double>(c) * lambda_per_internal); };
  return l(box.x0) + " " + l(box.y0) + " " + l(box.x1) + " " + l(box.y1) + " (λ)";
}

std::string thousands(int value) {
  std::string digits = std::to_string(value);
  for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(static_cast<std::size_t>(i), " ");
  return digits;
}

ExportArea effective_area(const PlotExportInput& input, const PlotExportForm& form) {
  return form.area == ExportArea::box && input.box ? ExportArea::box : ExportArea::cell;
}

/// PNM width: blank keeps the default; else 1..65535.
diag::Outcome<std::optional<int>> pnm_width(const PlotExportForm& form) {
  if (whole_number(form.pnm_width) == std::nullopt) {
    const bool blank = std::all_of(form.pnm_width.begin(), form.pnm_width.end(), [](char c) { return c == ' '; });
    if (blank) return std::optional<int>{};
    return diag::make(kUsageCode, "Width should be an integer number of pixels");
  }
  const long long width = *whole_number(form.pnm_width);
  if (width < 1 || width > kMaxPnmSide) {
    return diag::make(kPnmSizeCode, "PNM width " + form.pnm_width + " is outside 1 to " + std::to_string(kMaxPnmSide) +
                                        "; at most 65535 pixels on a side can be plotted.");
  }
  return std::optional<int>{static_cast<int>(width)};
}

/// One PNG side: blank takes the window's; else 1..16384.
diag::Outcome<int> png_side(const std::string& typed, int window_side, std::string_view name) {
  const bool blank = std::all_of(typed.begin(), typed.end(), [](char c) { return c == ' '; });
  const std::optional<long long> value = blank ? std::optional<long long>{window_side} : whole_number(typed);
  if (!value || *value < 1 || *value > kMaxPngExportSide) {
    return diag::make(display::codes::kExportSize, "PNG " + std::string{name} + " " +
                                                       (blank ? std::to_string(window_side) : typed) +
                                                       " is outside 1 to 16 384 pixels per side.");
  }
  return static_cast<int>(*value);
}

/// `plot postscript <file> [layers]` / `plot pnm <file> [width [layers]]`.
std::string plot_line(const PlotExportForm& form, const std::string& file, std::optional<int> width) {
  const std::string layers = form.layers.empty() ? std::string{} : " " + command_word(form.layers);
  if (form.format == ExportFormat::postscript) return "plot postscript " + command_word(file) + layers;
  if (form.format == ExportFormat::svg) return "plot svg " + command_word(file);
  std::string line = "plot pnm " + command_word(file);
  if (width || !layers.empty()) line += " " + std::to_string(width.value_or(kDefaultPnmWidth));
  return line + layers;
}

std::string coordinate(db::Coord c) {
  return std::to_string(c) + "i";
}

/// The lines of a PostScript, PNM or SVG export.
diag::Outcome<PlotExportPlan> command_plan(const PlotExportInput& input, const PlotExportForm& form,
                                           const std::string& file) {
  std::optional<int> width;
  if (form.format == ExportFormat::pnm) {
    diag::Outcome<std::optional<int>> w = pnm_width(form);
    if (!w.ok()) return w.error();
    width = w.value();
  }
  PlotExportPlan plan;
  const std::string line = plot_line(form, file, width);
  // Cell with a box in the root cell: the box is set to the cell for the
  // plot and restored (`plot` plots the box when it lies in the root cell).
  const bool move_box = plots_area(form.format) && effective_area(input, form) == ExportArea::cell && input.box;
  if (!move_box) {
    plan.lines = {line};
    return plan;
  }
  const db::Rect& b = input.cell_bbox;
  plan.lines = {"pushbox",
                "box values " + coordinate(b.x0) + " " + coordinate(b.y0) + " " + coordinate(b.x1) + " " +
                    coordinate(b.y1),
                line, "popbox"};
  return plan;
}

diag::Outcome<PlotExportPlan> png_plan(const PlotExportInput& input, const PlotExportForm& form,
                                       const std::string& file) {
  const diag::Outcome<int> w = png_side(form.png_width, input.window_width, "width");
  if (!w.ok()) return w.error();
  const diag::Outcome<int> h = png_side(form.png_height, input.window_height, "height");
  if (!h.ok()) return h.error();
  PlotExportPlan plan;
  plan.png = PngExport{file, w.value(), h.value()};
  plan.comment = "# PNG export of the window, " + std::to_string(w.value()) + " × " + std::to_string(h.value()) +
                 ", to " + file;
  return plan;
}

bool is_interrupt(const diag::Diagnostic& d) {
  std::string text = d.text;
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
  return text.find("interrupted") != std::string::npos;
}

void fill_area_rows(PlotExportView& view, const PlotExportInput& input, const PlotExportForm& form) {
  view.area_enabled = plots_area(form.format) && input.window;
  view.layers_enabled = view.area_enabled;
  view.box_available = input.box.has_value();
  view.area = effective_area(input, form);
  view.box_text = input.box ? box_text(*input.box, input.lambda_per_internal) : "no box in " + input.cell;
  view.cell_text = input.cell;
  view.layers_text = form.layers.empty() ? std::string{"Visible layers"} : form.layers;
  if (!plots_area(form.format)) view.whole_window_note = std::string{kWholeWindowNote};
}

void fill_size_rows(PlotExportView& view, const PlotExportInput& input, const PlotExportForm& form) {
  view.width_shown = form.format == ExportFormat::pnm;
  view.width_placeholder = std::to_string(kDefaultPnmWidth);
  view.size_shown = form.format == ExportFormat::png;
  if (!view.size_shown) return;
  view.size_text = std::to_string(input.window_width) + " × " + std::to_string(input.window_height) +
                   " px, the window size";
  view.size_note = "1 to " + thousands(kMaxPngExportSide) + " pixels per side (DISPLAY-EXPORT-001)";
  view.note = std::string{kPngTextNote};
}

}  // namespace

std::string_view export_extension(ExportFormat format) noexcept {
  switch (format) {
    case ExportFormat::postscript:
      return ".ps";
    case ExportFormat::pnm:
      return ".pnm";
    case ExportFormat::svg:
      return ".svg";
    case ExportFormat::png:
      return ".png";
  }
  return ".ps";
}

std::string export_file(const PlotExportInput& input, const PlotExportForm& form) {
  if (!form.file.empty()) return form.file;
  return (input.cell.empty() ? std::string{"plot"} : input.cell) + std::string{export_extension(form.format)};
}

PlotExportForm with_format(PlotExportForm form, ExportFormat format) {
  const std::string_view old_ext = export_extension(form.format);
  if (form.file.size() > old_ext.size() && form.file.ends_with(old_ext)) {
    form.file.resize(form.file.size() - old_ext.size());
    form.file += export_extension(format);
  }
  form.format = format;
  return form;
}

diag::Outcome<PlotExportPlan> plot_export_plan(const PlotExportInput& input, const PlotExportForm& form) {
  if (!input.window) return diag::make(kNoWindowCode, "No layout window to export: open a cell first.");
  const std::string file = export_file(input, form);
  if (form.format == ExportFormat::png) return png_plan(input, form, file);
  return command_plan(input, form, file);
}

PlotExportView plot_export_view(const PlotExportInput& input, const PlotExportForm& form) {
  PlotExportView view;
  view.format = static_cast<int>(form.format);
  fill_area_rows(view, input, form);
  fill_size_rows(view, input, form);
  view.file = export_file(input, form);
  const diag::Outcome<PlotExportPlan> plan = plot_export_plan(input, form);
  if (!plan.ok()) {
    view.error = "■ " + plan.error().code + " " + plan.error().text;
    return view;
  }
  const PlotExportPlan& p = plan.value();
  // The Command row: the plot line itself (the box lines around it are
  // listed after it), or the PNG comment.
  if (p.png) {
    view.command = p.comment;
  } else {
    view.command = p.lines.size() == 1 ? p.lines.front() : p.lines[2] + "   (box set to " + input.cell + ", then restored)";
  }
  view.can_export = true;
  return view;
}

PlotExportInput export_input(const editor::EditorState& editor) {
  PlotExportInput input;
  const view::LayoutWindow* window = editor.windows.current();
  const db::CellDef* root = window != nullptr ? window->root() : nullptr;
  if (root == nullptr) return input;
  input.window = true;
  input.cell = root->name();
  input.cell_bbox = root->bbox();
  const db::CellDef* box_root = editor.box_root != nullptr ? editor.box_root : editor.edit_root;
  if (editor.box && box_root == root) input.box = *editor.box;
  const cmd::CoordinateUnits units = editor::coordinate_units(editor);
  if (units.internal_per > 0) {
    input.lambda_per_internal = static_cast<double>(units.lambda_per) / static_cast<double>(units.internal_per);
  }
  const display::ExportOptions size = display::window_export_options(window->mapping());
  input.window_width = size.width;
  input.window_height = size.height;
  return input;
}

diag::Outcome<WindowPng> window_png(const editor::EditorState& editor, int width, int height, bool magic_compat) {
  const view::LayoutWindow* window = editor.windows.current();
  if (window == nullptr || window->root() == nullptr || !editor.technology || !editor.styles) {
    return diag::make(display::codes::kExportNoCell, "The window shows no cell, or its display styles are missing.");
  }
  if (width < 1 || height < 1 || width > display::kMaxPngSide || height > display::kMaxPngSide) {
    return diag::make(display::codes::kExportSize, "PNG size " + std::to_string(width) + " × " +
                                                        std::to_string(height) + " is outside 1 to 16 384 pixels per side.");
  }
  diag::Outcome<display::LayoutScene> scene =
      display::build_scene(*window->root(), *editor.technology, *editor.styles, editor.fonts,
                           display::window_scene_options(*window, magic_compat));
  if (!scene.ok()) return scene.error();
  display::ExportOptions options = display::window_export_options(window->mapping());
  if (options.width != width || options.height != height) {
    // Another size: what the window shows, fitted into it.
    options.width = width;
    options.height = height;
    options.view = view::ViewMapping::fit(view::ScreenRect{0, 0, width - 1, height - 1}, window->mapping().surface);
  }
  return WindowPng{std::move(scene).value(), options};
}

diag::Status write_window_png(const WindowPng& png, const std::filesystem::path& path) {
  diag::Outcome<plot::AtomicFile> file = plot::open_atomic(path);
  if (!file.ok()) return file.error();
  if (diag::Status written = display::export_png(png.scene, png.options, file.value().stream()); !written.ok()) {
    return written;  // the temporary file goes with `file`
  }
  return file.value().commit();
}

diag::Status export_window_png(const editor::EditorState& editor, int width, int height,
                               const std::filesystem::path& path, bool magic_compat) {
  const diag::Outcome<WindowPng> png = window_png(editor, width, height, magic_compat);
  if (!png.ok()) return png.error();
  return write_window_png(png.value(), path);
}

cmd::CommandResult run_export_lines(const std::vector<std::string>& lines, PlotRouteJobHost& jobs,
                                    const ExportLineRun& run) {
  // pushbox / box values / plot / popbox: the plot's result is the export's,
  // and popbox runs whatever the plot did (or whether it ran).
  cmd::CommandResult plot = cmd::CommandResult::success();
  for (const std::string& line : lines) {
    const bool is_plot = line.starts_with("plot ");
    if (jobs.cancel_requested() && line != "popbox") {
      if (is_plot) plot = cmd::CommandResult::failure(diag::make(::hefesto::ui::codes::kInterrupted, "[Interrupted]"));
      continue;
    }
    cmd::CommandResult r = jobs.command([&run, &line] { return run(line); });
    if (is_plot) plot = std::move(r);
  }
  return plot;
}

void PlotExportRun::begin(std::string file) {
  file_ = std::move(file);
  progress_.clear();
  running_ = true;
  cancel_requested_ = false;
}

void PlotExportRun::progress(std::string line) {
  if (running_) progress_ = std::move(line);
}

bool PlotExportRun::cancel(std::atomic<bool>& interrupt) {
  if (!running_) return false;
  interrupt.store(true, std::memory_order_relaxed);
  cancel_requested_ = true;
  return true;
}

bool PlotExportRun::stop(PlotRouteJobHost& jobs) {
  if (!running_ || !jobs.request_cancel()) return false;
  cancel_requested_ = true;
  return true;
}

std::string PlotExportRun::finish(const cmd::CommandResult& result) {
  const std::string line = export_result_line(file_, result, cancel_requested_);
  running_ = false;
  cancel_requested_ = false;
  progress_.clear();
  return line;
}

std::string PlotExportRun::title() const {
  return "Exporting " + file_;
}

std::string export_result_line(const std::string& file, const cmd::CommandResult& result, bool cancelled) {
  const bool interrupted =
      cancelled || std::any_of(result.diagnostics.begin(), result.diagnostics.end(), is_interrupt);
  if (interrupted) return "▲ [Interrupted]";
  if (result.ok()) return "● Exported " + file;
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.severity == diag::Severity::error) return "■ " + d.code + " " + d.text;
  }
  return "■ Export of " + file + " failed";
}

}  // namespace hefesto::shell

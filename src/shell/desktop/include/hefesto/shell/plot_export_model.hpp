// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// File > "Export Image…" (board docs/design/mockups/PlotExport.dc.html;
// openspec/changes/m10-plot-route/design.md D16, D17; capability plot-output
// "Plot export from the desktop"). The view model of the dialog: the
// format (PostScript, PNM, SVG, PNG); for PostScript and PNM the area (the
// box, or the window's cell) and the layers (the window's visible layers by
// default) plus the PNM width; for PNG the size; SVG and PNG export the
// whole window as drawn, so they offer no area or layer choice (board note 3).
//
// Export runs the console's own command (`plot postscript …`, `plot pnm …`,
// `plot svg …`) as typed lines through the window's command queue, so the
// console echoes it and its messages, and the plot reports progress and
// takes Ctrl-C / Interrupt as any long console command (the interrupt token
// the writers poll, design D16). The lines run as one job of a
// PlotRouteJobHost (run_export_lines): frames are drawn between the lines
// and while the plot reports, so the dialog's Stop takes a click during the
// export and ends the plot at its next check of the token. For the Cell area with a box in the root
// cell the lines save the box, set it to the cell's bounding box, plot and
// restore it (`pushbox`, `box values …`, `plot …`, `popbox`; board note 1).
// PNG has no Magic command: it is the view export of hefesto-rendering
// (display::export_png) written through plot::AtomicFile, and the console
// shows a comment line (board note 4). Bitmap-font text is not drawn in the
// PNG (Q-MISC-111 (a)); the dialog says so.
//
// Toolkit-free and unit-tested (tests/unit/shell/plot_export_model_test.cpp).
//
// Owner: SHELL (openspec/changes/m10-plot-route/design.md D3).

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <functional>

#include "hefesto/cmd/command.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/display/export/export.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/shell/plot_route_job_host.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::shell {

enum class ExportFormat : std::uint8_t { postscript, pnm, svg, png };
enum class ExportArea : std::uint8_t { box, cell };

/// The Format segments, in board order.
inline constexpr std::string_view kExportFormatLabels[] = {"PostScript", "PNM", "SVG", "PNG"};

/// `plot pnm`'s width when none is typed (Magic's default, plotCmd.c).
inline constexpr int kDefaultPnmWidth = 1000;
/// Largest PNM side (Q-MISC-49, PLOT-PNM-003) and PNG side (D18, DISPLAY-EXPORT-001).
inline constexpr int kMaxPnmSide = 65535;
inline constexpr int kMaxPngExportSide = 16384;

/// The Note row of the PNG dialog (Q-MISC-111 (a)).
inline constexpr std::string_view kPngTextNote =
    "◆ Bitmap-font label text and cell names are not drawn in the PNG yet (Q-MISC-111 (a)).";
/// SVG and PNG: why Area and Layers are disabled.
inline constexpr std::string_view kWholeWindowNote =
    "SVG and PNG export the window as drawn: no area or layer choice";

/// What the dialog shows of the session (export_input() reads it).
struct PlotExportInput {
  bool window = false;                  // a layout window showing a cell
  std::string cell;                     // that window's root cell
  db::Rect cell_bbox;                   // its bounding box (internal units)
  std::optional<db::Rect> box;          // the box, when it lies in that root cell
  double lambda_per_internal = 1.0;     // for the box text (λ)
  int window_width = 0;                 // the window in pixels (the PNG default size)
  int window_height = 0;
};

/// What the user chose (the dialog's fields as typed).
struct PlotExportForm {
  ExportFormat format = ExportFormat::postscript;
  ExportArea area = ExportArea::box;  // Box falls back to Cell when there is no box
  std::string layers;                 // empty: the window's visible layers
  std::string file;                   // empty: "<cell>.<ext>"
  std::string pnm_width;              // blank keeps `plot pnm`'s default
  std::string png_width;              // blank: the window's width
  std::string png_height;             // blank: the window's height
};

struct PlotExportView {
  std::string title = "Export Image";
  int format = 0;                    // index into kExportFormatLabels
  bool area_enabled = true;          // PostScript and PNM
  bool box_available = false;        // a box lies in the root cell
  ExportArea area = ExportArea::cell;
  std::string box_text;              // "0 0 120 80 (λ)" / "no box in inv"
  std::string cell_text;             // the cell's name
  bool layers_enabled = true;
  std::string layers_text;           // "Visible layers" or the typed list
  std::string whole_window_note;     // SVG and PNG
  bool width_shown = false;          // PNM
  std::string width_placeholder;     // "1000"
  bool size_shown = false;           // PNG
  std::string size_text;             // "815 × 718 px, the window size"
  std::string size_note;             // the cap
  std::string note;                  // PNG: kPngTextNote
  std::string file;                  // the file Export writes
  std::string command;               // the Command row
  std::string error;                 // "■ <code> <text>"; empty when Export can run
  bool can_export = false;

  friend bool operator==(const PlotExportView&, const PlotExportView&) = default;
};

/// A PNG export (no console command).
struct PngExport {
  std::string file;
  int width = 0;
  int height = 0;

  friend bool operator==(const PngExport&, const PngExport&) = default;
};

/// What Export does: console lines to run in order, or a PNG export with
/// its console comment line.
struct PlotExportPlan {
  std::vector<std::string> lines;
  std::optional<PngExport> png;
  std::string comment;  // PNG: "# PNG export of the window, 815 × 718, to inv.png"
};

/// The file extension of `format` (".ps", ".pnm", ".svg", ".png").
[[nodiscard]] std::string_view export_extension(ExportFormat format) noexcept;

/// The file Export writes: the typed one, or "<cell><ext>" when blank.
[[nodiscard]] std::string export_file(const PlotExportInput& input, const PlotExportForm& form);

/// The form after switching to `format`: a file that ends in the old
/// format's extension gets the new one ("inv.ps" -> "inv.pnm").
[[nodiscard]] PlotExportForm with_format(PlotExportForm form, ExportFormat format);

/// The dialog's rows, Command preview and validation.
[[nodiscard]] PlotExportView plot_export_view(const PlotExportInput& input, const PlotExportForm& form);

/// What Export runs, or the validation error (PLOT-CMD-001, PLOT-CMD-002,
/// PLOT-PNM-003, DISPLAY-EXPORT-001 texts).
[[nodiscard]] diag::Outcome<PlotExportPlan> plot_export_plan(const PlotExportInput& input,
                                                            const PlotExportForm& form);

/// The input from a session: its current layout window, root cell, box
/// (when it lies in that cell) and the window's pixel size (its view
/// mapping's screen area, as display::window_export_options gives it).
[[nodiscard]] PlotExportInput export_input(const editor::EditorState& editor);

/// Writes the current layout window as a PNG of `width` × `height` pixels
/// to `path` through plot::AtomicFile: the window as drawn (its view
/// mapping, fitted to the size when it differs from the window's), the
/// session's display styles and fonts. DISPLAY-EXPORT-004 without a window,
/// DISPLAY-EXPORT-001 for a bad size, PLOT-IO-001 when the file cannot be
/// written; nothing is left at the target on failure. The export is one
/// pure step (design D16): it is not cancelled midway.
[[nodiscard]] diag::Status export_window_png(const editor::EditorState& editor, int width, int height,
                                             const std::filesystem::path& path, bool magic_compat);

/// export_window_png in two steps, so the dialog writes the file off the
/// command thread (design D16: the view export is a pure function of an
/// immutable scene): window_png reads the session on the command thread
/// (the scene and the export options; the same diagnostics as
/// export_window_png before the file), write_window_png only writes.
struct WindowPng {
  display::LayoutScene scene;
  display::ExportOptions options;
};
[[nodiscard]] diag::Outcome<WindowPng> window_png(const editor::EditorState& editor, int width, int height,
                                                  bool magic_compat);
[[nodiscard]] diag::Status write_window_png(const WindowPng& png, const std::filesystem::path& path);

/// Runs one console line of an export (the window's run_script_action).
using ExportLineRun = std::function<cmd::CommandResult(const std::string& line)>;

/// Runs Export's console lines, each as one command of the running job of
/// `jobs` (frames are drawn after each line and while the plot reports;
/// Stop then ends the plot at its next check of the interrupt token). The
/// plot line's result is the export's. After Stop between two lines, the
/// lines not yet run are skipped, except `popbox`, which restores the box
/// `pushbox` saved; a skipped plot line answers UI-INTERRUPT-001.
cmd::CommandResult run_export_lines(const std::vector<std::string>& lines, PlotRouteJobHost& jobs,
                                    const ExportLineRun& run);

/// An export in progress (board tile 5): the file, the progress line the
/// plot writer printed last, Cancel through the interrupt token.
class PlotExportRun {
 public:
  /// Starts following an export to `file`.
  void begin(std::string file);
  /// A progress line of the writer (`plot`'s console output).
  void progress(std::string line);
  /// Cancel: sets the interrupt token (as Ctrl-C) while running; false when
  /// nothing runs.
  bool cancel(std::atomic<bool>& interrupt);
  /// The dialog's Stop through the export's job host (request_cancel: the
  /// token is set while a line runs); false when nothing runs or the job
  /// cannot be stopped (a PNG export is one step).
  bool stop(PlotRouteJobHost& jobs);
  /// The export ended with `result`: the console line to show
  /// ("● Exported inv.ps", "▲ [Interrupted]", "■ PLOT-CMD-004 …").
  std::string finish(const cmd::CommandResult& result);

  [[nodiscard]] bool running() const noexcept { return running_; }
  [[nodiscard]] bool cancel_requested() const noexcept { return cancel_requested_; }
  [[nodiscard]] const std::string& file() const noexcept { return file_; }
  /// "Exporting inv.pnm" and the last progress line.
  [[nodiscard]] std::string title() const;
  [[nodiscard]] const std::string& last_progress() const noexcept { return progress_; }

 private:
  std::string file_;
  std::string progress_;
  bool running_ = false;
  bool cancel_requested_ = false;
};

/// The console/status line for an export result: "● Exported <file>",
/// "▲ [Interrupted]" for an interrupted plot (PLOT-*-interrupt codes, or
/// cancelled), else "■ <code> <text>" of its first error.
[[nodiscard]] std::string export_result_line(const std::string& file, const cmd::CommandResult& result,
                                             bool cancelled);

}  // namespace hefesto::shell

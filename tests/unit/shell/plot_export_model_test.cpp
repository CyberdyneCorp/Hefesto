// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// File > "Export Image…" (openspec/changes/m10-plot-route task 13.2; board
// docs/design/mockups/PlotExport.dc.html): the dialog's view model (the
// command per format and option, the width and size caps, the PNG note),
// the export run's cancel through the interrupt token, the menu entry, and
// the "Export as PostScript" scenario run headless: the dialog's lines go
// through the command layer as the console's do and write the same file as
// the typed command.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

#include "../plot/cmd/plot_fixture.hpp"
#include "hefesto/display/export/export.hpp"
#include "hefesto/gui/wrapper.hpp"
#include "hefesto/shell/menu_bar_model.hpp"
#include "hefesto/shell/plot_export_model.hpp"
#include "hefesto/ui/line.hpp"

using namespace hefesto;
using namespace hefesto::shell;

#define EXPORT_REQ "[cap:plot-output][req:Plot export from the desktop]"

namespace {

PlotExportInput inv_input() {
  PlotExportInput input;
  input.window = true;
  input.cell = "inv";
  input.cell_bbox = db::Rect{-10, -20, 200, 100};
  input.box = db::Rect{0, 0, 120, 80};
  input.window_width = 815;
  input.window_height = 718;
  return input;
}

std::vector<std::string> plan_lines(const PlotExportInput& input, const PlotExportForm& form) {
  const auto plan = plot_export_plan(input, form);
  REQUIRE(plan.ok());
  return plan.value().lines;
}

}  // namespace

TEST_CASE("Export Image builds the console command of each format", EXPORT_REQ) {
  const PlotExportInput input = inv_input();
  PlotExportForm form;
  CHECK(plan_lines(input, form) == std::vector<std::string>{"plot postscript inv.ps"});
  form.layers = "metal1,poly";
  CHECK(plan_lines(input, form) == std::vector<std::string>{"plot postscript inv.ps metal1,poly"});
  form.layers.clear();
  form = with_format(form, ExportFormat::pnm);
  CHECK(plan_lines(input, form) == std::vector<std::string>{"plot pnm inv.pnm"});
  form.pnm_width = "1024";
  CHECK(plan_lines(input, form) == std::vector<std::string>{"plot pnm inv.pnm 1024"});
  form.pnm_width.clear();
  form.layers = "m1";
  // Layers need the width before them: plot pnm's default.
  CHECK(plan_lines(input, form) == std::vector<std::string>{"plot pnm inv.pnm 1000 m1"});
  form = with_format(form, ExportFormat::svg);
  CHECK(plan_lines(input, form) == std::vector<std::string>{"plot svg inv.svg"});  // no area or layers
  form.file = "/tmp/my plots/inv.svg";
  CHECK(plan_lines(input, form) == std::vector<std::string>{"plot svg {/tmp/my plots/inv.svg}"});
}

TEST_CASE("Export Image's Cell area sets the box for the plot and restores it", EXPORT_REQ) {
  PlotExportInput input = inv_input();
  PlotExportForm form;
  form.area = ExportArea::cell;
  CHECK(plan_lines(input, form) ==
        std::vector<std::string>{"pushbox", "box values -10i -20i 200i 100i", "plot postscript inv.ps", "popbox"});
  CHECK(plot_export_view(input, form).command == "plot postscript inv.ps   (box set to inv, then restored)");
  // Without a box in the root cell `plot` already plots the cell; Box falls back to Cell.
  input.box.reset();
  form.area = ExportArea::box;
  CHECK(plan_lines(input, form) == std::vector<std::string>{"plot postscript inv.ps"});
  const PlotExportView view = plot_export_view(input, form);
  CHECK(view.area == ExportArea::cell);
  CHECK_FALSE(view.box_available);
  CHECK(view.box_text == "no box in inv");
}

TEST_CASE("Export Image rows follow the format", EXPORT_REQ) {
  const PlotExportInput input = inv_input();
  PlotExportForm form;
  PlotExportView view = plot_export_view(input, form);
  CHECK(view.area_enabled);
  CHECK(view.layers_enabled);
  CHECK(view.layers_text == "Visible layers");
  CHECK(view.box_text == "0 0 120 80 (λ)");
  CHECK_FALSE(view.width_shown);
  CHECK(view.command == "plot postscript inv.ps");
  CHECK(view.can_export);
  view = plot_export_view(input, with_format(form, ExportFormat::svg));
  CHECK_FALSE(view.area_enabled);
  CHECK_FALSE(view.layers_enabled);
  CHECK(view.whole_window_note == kWholeWindowNote);
  view = plot_export_view(input, with_format(form, ExportFormat::png));
  CHECK(view.size_shown);
  CHECK(view.size_text == "815 × 718 px, the window size");
  CHECK(view.size_note == "1 to 16 384 pixels per side (DISPLAY-EXPORT-001)");
  // Q-MISC-111 (a): the PNG leaves bitmap-font text out, and says so.
  CHECK(view.note == kPngTextNote);
  CHECK(view.command == "# PNG export of the window, 815 × 718, to inv.png");
  CHECK(view.file == "inv.png");
}

TEST_CASE("Export Image checks the PNM width and PNG size against their caps", EXPORT_REQ) {
  const PlotExportInput input = inv_input();
  PlotExportForm form = with_format({}, ExportFormat::pnm);
  for (const char* bad : {"0", "65536", "-4"}) {
    form.pnm_width = bad;
    const PlotExportView view = plot_export_view(input, form);
    INFO(bad);
    CHECK_FALSE(view.can_export);
    CHECK(view.error.starts_with("■ PLOT-PNM-003 "));
  }
  form.pnm_width = "12a";
  CHECK(plot_export_view(input, form).error == "■ PLOT-CMD-001 Width should be an integer number of pixels");
  form.pnm_width = "65535";
  CHECK(plot_export_view(input, form).can_export);

  form = with_format({}, ExportFormat::png);
  form.png_width = "16385";
  CHECK(plot_export_view(input, form).error.starts_with("■ DISPLAY-EXPORT-001 "));
  form.png_width = "0";
  CHECK_FALSE(plot_export_view(input, form).can_export);
  form.png_width = "16384";
  form.png_height = "1";
  const auto plan = plot_export_plan(input, form);
  REQUIRE(plan.ok());
  CHECK(plan.value().png == PngExport{"inv.png", 16384, 1});
  CHECK(plan.value().lines.empty());
}

TEST_CASE("Export Image without a layout window cannot export", EXPORT_REQ) {
  const PlotExportView view = plot_export_view(PlotExportInput{}, PlotExportForm{});
  CHECK_FALSE(view.can_export);
  CHECK(view.error.starts_with("■ PLOT-CMD-002 "));
}

TEST_CASE("switching the format changes a default extension only", EXPORT_REQ) {
  PlotExportForm form;
  form.file = "out/inv.ps";
  CHECK(with_format(form, ExportFormat::pnm).file == "out/inv.pnm");
  form.file = "inv.eps";
  CHECK(with_format(form, ExportFormat::svg).file == "inv.eps");
}

TEST_CASE("Cancel sets the interrupt token and the export ends interrupted", EXPORT_REQ) {
  std::atomic<bool> token{false};
  PlotExportRun run;
  CHECK_FALSE(run.cancel(token));  // nothing runs
  CHECK_FALSE(token.load());
  run.begin("inv.pnm");
  CHECK(run.title() == "Exporting inv.pnm");
  CHECK(run.cancel(token));
  CHECK(token.load());
  CHECK(run.finish(cmd::CommandResult::success()) == "▲ [Interrupted]");
  CHECK_FALSE(run.running());
  // A writer that stopped on the token reports it.
  run.begin("inv.pnm");
  CHECK(run.finish(cmd::CommandResult::failure(diag::make("PLOT-PNM-009", " *** interrupted ***"))) ==
        "▲ [Interrupted]");
  // Errors as the board's console shows them (■ code text).
  CHECK(export_result_line("/ro/inv.svg",
                           cmd::CommandResult::failure(diag::make("PLOT-CMD-004", "Could not open file")), false) ==
        "■ PLOT-CMD-004 Could not open file");
  CHECK(export_result_line("inv.ps", cmd::CommandResult::success(), false) == "● Exported inv.ps");
}

TEST_CASE("File > Export Image… follows Write GDS", EXPORT_REQ) {
  MenuBarView view = menu_bar_view(gui::wrapper_menus(".layout1", true), {}, {}, {});
  add_export_image_item(view);
  const MenuBarMenu& file = view.menus.front();
  REQUIRE(file.title == "File");
  const auto gds = std::find_if(file.items.begin(), file.items.end(),
                                [](const MenuBarItem& i) { return i.label == "Write GDS"; });
  REQUIRE(gds != file.items.end());
  REQUIRE(gds + 1 != file.items.end());
  CHECK((gds + 1)->label == kExportImageLabel);
  CHECK((gds + 1)->script == kExportImageScript);
  CHECK((gds + 1)->enabled);
}

TEST_CASE("Export as PostScript", EXPORT_REQ) {
  // GIVEN a layout window with a box in its root cell
  plot::test::Session s;
  s.cell_in_window("chip");
  s.ok("box 0 0 10 10");
  s.ok("paint m1");
  s.ok("box 20 20 30 30");
  s.ok("paint m1");
  s.ok("box 0 0 10 10");
  const PlotExportInput input = export_input(s.editor);
  REQUIRE(input.window);
  REQUIRE(input.box == db::Rect{0, 0, 10, 10});
  // WHEN the user picks PostScript and the file chip.ps
  PlotExportForm form;
  form.file = s.path("chip.ps");
  const std::vector<std::string> lines = plan_lines(input, form);
  // THEN the console shows `plot postscript chip.ps` (the line the dialog
  // runs through the command layer) and the file is the one the command writes
  REQUIRE(lines == std::vector<std::string>{"plot postscript " + s.path("chip.ps")});
  for (const std::string& line : lines) s.ok(line);
  const std::string from_dialog = s.file("chip.ps");
  REQUIRE_FALSE(from_dialog.empty());
  std::filesystem::remove(s.dir / "chip.ps");
  s.ok("plot postscript " + s.path("chip.ps"));
  CHECK(s.file("chip.ps") == from_dialog);

  // The Cell area plots the whole cell and leaves the box as it was.
  form.area = ExportArea::cell;
  form.file = s.path("cell.ps");
  for (const std::string& line : plan_lines(input, form)) s.ok(line);
  CHECK(s.editor.box == db::Rect{0, 0, 10, 10});
  s.ok("box 0 0 30 30");
  s.ok("plot postscript " + s.path("whole.ps"));
  CHECK(s.file("cell.ps") == s.file("whole.ps"));
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `plot svg` (capability plot-output "SVG plot"; design D4, D10): the
// window's scene written by the view export (display::export_window_svg) at
// the pixel size of the window's screen area, through the plot's atomic
// file, in both magic-compat settings (Q-MISC-52 ON-mode deviation). The
// `plot` command has checked the window and the argument count before it
// calls run_plot_svg.
//
// Owner: EXPORT (stub by PLOTCMD).

#include "plot/cmd/svg_case.hpp"

#include <filesystem>
#include <optional>
#include <string_view>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/display/export/export.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/plot/io/atomic_file.hpp"
#include "plot/cmd/region.hpp"

namespace hefesto::plot::detail {

namespace {

constexpr std::string_view kCannotOpen = "PLOT-CMD-004";

/// The styles a session without display styles draws with: the
/// technology's styletype for Magic's null display (`7bit`), from "." and
/// the startup's library path; empty when none is found (DISPLAY-EXPORT-004).
std::optional<display::StyleSet> fallback_styles(cmd::CommandContext& context, const editor::EditorState& ed,
                                                 bool compat) {
  if (ed.styles || !ed.technology) {
    return std::nullopt;
  }
  return display::null_display_styles(context.services().files, *ed.technology, ed.style_dirs, compat);
}

}  // namespace

cmd::CommandResult run_plot_svg(cmd::CommandContext& context, const PlotRequest& request) {
  diag::Outcome<editor::EditorState*> editor = cmd::require_editor(context);
  if (!editor.ok()) {
    return cmd::CommandResult::failure(editor.error());
  }
  const editor::EditorState& ed = *editor.value();
  const view::LayoutWindow* window = plot_window(ed);
  if (window == nullptr) {
    return cmd::CommandResult::failure(no_window());
  }
  const bool compat = context.project().compat.magic_compat;
  diag::Outcome<AtomicFile> file = open_atomic(with_default_extension(request.file, ".svg", compat));
  if (!file.ok()) {
    // Magic's Cairo surface fails silently on a file it cannot create
    // (proposed Q-MISC-113): ON writes nothing and reports nothing.
    return compat ? cmd::CommandResult::success()
                  : cmd::CommandResult::failure(
                        diag::make(kCannotOpen, "Couldn't write SVG file \"" + request.file + "\"."));
  }
  const std::optional<display::StyleSet> fallback = fallback_styles(context, ed, compat);
  const display::StyleSet* styles = ed.styles ? &*ed.styles : (fallback ? &*fallback : nullptr);
  const display::WindowSources sources{ed.technology.get(), styles, &ed.fonts, compat};
  if (diag::Status written = display::export_window_svg(*window, sources, file.value().stream()); !written.ok()) {
    return cmd::CommandResult::failure(written.error());  // the temporary file goes with `file`
  }
  diag::Status done = file.value().commit();
  return done.ok() ? cmd::CommandResult::success() : cmd::CommandResult::failure(done.error());
}

}  // namespace hefesto::plot::detail

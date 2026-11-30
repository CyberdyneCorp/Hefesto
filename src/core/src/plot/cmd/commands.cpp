// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plot` command (capability plot-output "Plot command and plotted
// region", "Plot parameters", "Plot output safety and limits"; design D7).
// A port of Magic's CmdPlot with the option set of Q-MISC-51 (a):
// postscript, pnm, svg, parameters, help (Magic's Lookup: unique prefix,
// letters compared without case). Magic's help and error texts, without
// the versatec line. Every output goes through plot::AtomicFile
// (Q-MISC-53): `postscript` writes the name as typed, `pnm` appends `.pnm`
// by Q-MISC-55's rule (plot::with_default_extension), `svg` is EXPORT's
// case (plot/cmd/svg_case.hpp).
//
// Magic prints its usage errors with TxError and returns normally, so the
// command fails without raising (the Tcl result stays empty, as Magic's)
// and the text goes to standard error; listings go to standard output.
// (Magic ref: plot/plotCmd.c:89-361)
//
// Owner: PLOTCMD (the `svg` case: EXPORT).

#include "hefesto/plot/cmd/commands.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/keywords.hpp"
#include "hefesto/db/layer_list.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/plot/io/atomic_file.hpp"
#include "hefesto/plot/pnm/pnm.hpp"
#include "hefesto/plot/ps/postscript.hpp"
#include "hefesto/tech/commands.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/state.hpp"
#include "plot/cmd/region.hpp"
#include "plot/cmd/svg_case.hpp"
#include "plot/params/numbers.hpp"

namespace hefesto::plot {

namespace {

using cmd::CommandContext;
using cmd::CommandResult;
using cmd::Invocation;

constexpr std::string_view kUsage = "PLOT-CMD-001";
constexpr std::string_view kReport = "PLOT-CMD-003";
constexpr std::string_view kCannotOpen = "PLOT-CMD-004";

enum Option : std::uint8_t { kPostscript, kPnm, kSvg, kParameters, kHelp };

// Magic's cmdPlotOption[] without `versatec` (Q-MISC-51 (a)); the help
// prints each entry after "    plot ".
constexpr std::array<std::string_view, 5> kOptionHelp = {
    "postscript file [layers]    generate PostScript file for what's\n"
    "                                     underneath the box",
    "pnm file [width [layers]]   generate PNM file for what's\n"
    "\t\t                     underneath the box",
    "svg file\t\t     generate SVG file for the whole window",
    "parameters [name value]     set or print out plotting parameters",
    "help                        print this help information",
};

void report(CommandContext& ctx, std::string text) {
  if (text.ends_with('\n')) {
    text.pop_back();
  }
  ctx.emit(diag::make(kReport, std::move(text)));
}

std::string help_text() {
  std::string text = "The \"plot\" commands are:\n";
  for (const std::string_view entry : kOptionHelp) {
    text += "    plot " + std::string{entry} + "\n";
  }
  return text;
}

CommandResult usage(std::string_view head, Option option) {
  return CommandResult::failure(
      diag::make(kUsage, std::string{head} + ":\n    plot " + std::string{kOptionHelp[option]}));
}

CommandResult parameters(CommandContext& ctx, Params& params, const Invocation& inv) {
  if (inv.args.size() == 1) {
    std::ostringstream listing;
    params.print(listing);
    report(ctx, listing.str());
    return CommandResult::success();
  }
  if (inv.args.size() != 3) {
    return usage("Wrong arguments", kParameters);
  }
  diag::Status set = params.set(inv.args[1], inv.args[2]);
  if (set.ok()) {
    return CommandResult::success();
  }
  if (is_unknown_parameter(set.error())) {
    std::ostringstream listing;
    params.print(listing);
    report(ctx, listing.str());
  }
  return CommandResult::failure(set.error());
}

// The argument count check of each output option and the request it gives.
std::optional<CommandResult> check_arguments(Option option, const Invocation& inv, PlotRequest& request) {
  const std::size_t n = inv.args.size();
  if (option == kPostscript && (n == 2 || n == 3)) {
    request.layers = n == 3 ? inv.args[2] : std::string{};
    return std::nullopt;
  }
  if (option == kSvg && n == 2) {
    return std::nullopt;
  }
  if (option != kPnm) {
    return usage("Wrong number of arguments", option);
  }
  if (n > 4) {
    return usage("Too many arguments", kPnm);
  }
  if (n < 2) {
    return usage("Too few arguments", kPnm);
  }
  if (n >= 3) {
    if (!detail::magic_is_int(inv.args[2])) {
      return CommandResult::failure(diag::make(kUsage, "Width should be an integer number of pixels"));
    }
    request.pnm_width = detail::magic_atoi(inv.args[2]);
  }
  request.layers = n == 4 ? inv.args[3] : std::string{};
  return std::nullopt;
}

// RtrTechLine over one `router` section: the widths of its `layer1`
// (metal) and `layer2` (poly) lines, 2 when absent or not positive.
std::pair<int, int> router_section_widths(const tech::RawSection& section) {
  int metal = 2;  // RtrTechInit at each section
  int poly = 2;
  for (const tech::RawLine& line : section.lines) {
    if (line.tokens.size() < 3 || (line.tokens[0] != "layer1" && line.tokens[0] != "layer2")) {
      continue;
    }
    const int width = detail::magic_atoi(line.tokens[2]);
    if (width > 0) {
      (line.tokens[0] == "layer1" ? metal : poly) = width;
    }
  }
  return {metal, poly};
}

// max(RtrMetalWidth, RtrPolyWidth): the widths of the `layer1` and
// `layer2` lines of the last `router` section (Magic's RtrTechLine; 2 when
// absent or not positive). The router section is otherwise not read.
int router_width(const tech::Technology& tech) {
  std::pair<int, int> widths{2, 2};
  for (const tech::RawSection& section : tech.raw_sections()) {
    if (section.name == "router") {
      widths = router_section_widths(section);
    }
  }
  return std::max(widths.first, widths.second);
}

PlotContext writer_context(CommandContext& ctx, const editor::EditorState& editor) {
  PlotContext context;
  context.magic_compat = ctx.project().compat.magic_compat;
  context.router_width = router_width(*editor.technology);
  context.sink = &ctx.sink();
  context.cancel = &ui::state(editor).interrupt_pending;  // Ctrl-C (Magic's SigInterruptPending)
  context.progress = [&ctx](const std::string& line) { report(ctx, line); };
  return context;
}

CommandResult commit(AtomicFile& file) {
  diag::Status done = file.commit();
  return done.ok() ? CommandResult::success() : CommandResult::failure(done.error());
}

CommandResult plot_postscript(CommandContext& ctx, const editor::EditorState& editor, const Region& region,
                              const PlotRequest& request) {
  if (diag::Status area = check_postscript_area(region); !area.ok()) {
    return CommandResult::failure(area.error());
  }
  diag::Outcome<AtomicFile> file = open_atomic(request.file);
  if (!file.ok()) {
    return CommandResult::failure(diag::make(kCannotOpen, "Couldn't write PS file \"" + request.file + "\"."));
  }
  const diag::Status written =
      write_postscript(region, editor.technology->plot(), editor.plot, writer_context(ctx, editor), file.value().stream());
  if (!written.ok()) {
    return CommandResult::failure(written.error());  // the temporary file goes with `file`
  }
  return commit(file.value());
}

// The technology, where the display styles of the default colours are
// found when the technology has no `plot` section (the session's styles,
// then the current and the technology's directory, as the loader does),
// and whether the session is headless (Magic's null display).
PnmScene pnm_scene(CommandContext& ctx, const editor::EditorState& editor) {
  PnmScene scene;
  scene.technology = editor.technology.get();
  scene.styles.session = editor.styles ? &*editor.styles : nullptr;
  scene.null_display = !editor.styles.has_value();  // headless: Magic's null display (Q-MISC-108)
  scene.styles.files = &ctx.services().files;
  scene.styles.search_dirs = {platform::Path{"."}};
  if (!editor.technology->file_name().empty()) {
    scene.styles.search_dirs.push_back(platform::Path{editor.technology->file_name()}.parent_path());
  }
  return scene;
}

// write_pnm reports its own refusals (no plot section, a bad width, an
// empty region) and writes nothing then: the file is kept only when it
// returns an image of positive size.
CommandResult plot_pnm(CommandContext& ctx, const editor::EditorState& editor, const Region& region,
                       const PlotRequest& request) {
  const std::filesystem::path path = with_default_extension(request.file, ".pnm", ctx.project().compat.magic_compat);
  diag::Outcome<AtomicFile> file = open_atomic(path);
  if (!file.ok()) {
    return CommandResult::failure(
        diag::make(kCannotOpen, "Could not open file `" + request.file + "' for writing"));
  }
  const diag::Outcome<PnmInfo> image = write_pnm(region, editor.technology->plot(), editor.plot, writer_context(ctx, editor),
                                                 request.pnm_width, file.value().stream(), pnm_scene(ctx, editor));
  if (!image.ok()) {
    return CommandResult::failure(image.error());
  }
  if (image.value().width <= 0 || image.value().height <= 0) {
    return CommandResult::success();  // nothing plotted: the temporary file is removed
  }
  return commit(file.value());
}

CommandResult output(CommandContext& ctx, editor::EditorState& editor, Option option, const Invocation& inv) {
  if (detail::plot_window(editor) == nullptr) {
    return CommandResult::failure(detail::no_window());
  }
  PlotRequest request;
  if (std::optional<CommandResult> bad = check_arguments(option, inv, request)) {
    return std::move(*bad);
  }
  request.file = inv.args[1];
  if (option == kSvg) {
    request.format = Format::svg;
    return detail::run_plot_svg(ctx, request);
  }
  request.format = option == kPnm ? Format::pnm : Format::postscript;
  diag::Outcome<Region> region = resolve_region(editor, request);
  if (!region.ok()) {
    if (db::is_bad_layer_name(region.error())) {
      report(ctx, tech::layer_names_text(*editor.technology));
    }
    return CommandResult::failure(region.error());
  }
  return option == kPnm ? plot_pnm(ctx, editor, region.value(), request)
                        : plot_postscript(ctx, editor, region.value(), request);
}

CommandResult run_plot(CommandContext& ctx, const Invocation& inv) {
  diag::Outcome<editor::EditorState*> editor = cmd::require_editor(ctx);
  if (!editor.ok()) {
    return CommandResult::failure(editor.error());
  }
  if (inv.args.empty()) {
    report(ctx, help_text());
    return CommandResult::success();
  }
  const cmd::LookupResult found = cmd::lookup(inv.args[0], kOptionHelp);
  if (found.match != cmd::Match::found) {
    report(ctx, help_text());
    return CommandResult::failure(diag::make(kUsage, "\"" + inv.args[0] + "\" isn't a valid plot option."));
  }
  const auto option = static_cast<Option>(found.index);
  if (option == kHelp) {
    report(ctx, help_text());
    return CommandResult::success();
  }
  if (option == kParameters) {
    return parameters(ctx, editor.value()->plot, inv);
  }
  return output(ctx, *editor.value(), option, inv);
}

}  // namespace

bool register_plot_command(cmd::CommandRegistry& registry) {
  cmd::CommandSpec spec{
      "plot", "plot type [args]",
      "Writes a hardcopy plot of the box area as PostScript, PNM or SVG; `plot parameters` lists and sets the "
      "plot parameters (capability plot-output).",
      run_plot};
  return !registry.add(std::move(spec)).has_value();
}

}  // namespace hefesto::plot

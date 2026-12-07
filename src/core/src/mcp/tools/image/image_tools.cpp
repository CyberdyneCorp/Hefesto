// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// view_image, plot_image and view3d_image (see image_tools.hpp).
//
// Owner: RUN-RES (m11-agent-mcp-server round 2, task 13.5).

#include "hefesto/mcp/tools/image/image_tools.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/display/export/export.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/image/png.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/undo/db_recorder.hpp"

namespace hefesto::mcp::image {

namespace {

using tools::CallContext;
using tools::ToolResult;

constexpr int kDefaultWidth = 1'024;
constexpr int kDefaultPlotWidth = 1'000;  // `plot pnm`'s own default
constexpr int kDefault3dHeight = 768;

std::mutex& renderer_mutex() {
  static std::mutex m;
  return m;
}

View3dRenderer& renderer_slot() {
  static View3dRenderer r;
  return r;
}

const Limits& limits(const CallContext& ctx) {
  return ctx.effective_limits();
}

std::string joined(const Json& layers) {
  std::string out;
  for (const Json& l : layers) {
    out += (out.empty() ? "" : ",") + l.get<std::string>();
  }
  return out;
}

diag::Diagnostic too_large(std::string text) {
  return diag::make(codes::kImageTooLarge, std::move(text));
}

/// `cell` of the arguments, or the cell shown in the layout window.
diag::Outcome<db::CellDef*> image_cell(CallContext& ctx, const Json& args) {
  if (args.contains("cell")) {
    return support::find_cell(ctx, args.at("cell"));
  }
  return support::window_cell(ctx, args);
}

/// `region` of the arguments, or the cell's bounding box.
diag::Outcome<db::Rect> image_region(CallContext& ctx, const Json& args, const db::CellDef& cell) {
  if (args.contains("region")) {
    return support::rect_arg(ctx, args.at("region"));
  }
  if (cell.bbox().is_null() || cell.bbox().width() <= 0 || cell.bbox().height() <= 0) {
    return diag::make(codes::kOffGrid, "The cell " + cell.name() + " is empty; give a `region`.");
  }
  return cell.bbox();
}

/// The pixel size: `width` (default `fallback`) and `height` (default: the
/// region's aspect); MCP-LIMIT-007 over the side limit.
diag::Outcome<std::pair<int, int>> image_size(CallContext& ctx, const Json& args, const db::Rect& region,
                                              int fallback) {
  const auto max_side = static_cast<std::int64_t>(limits(ctx).max_image_side);
  const std::int64_t w = support::int_arg(args, "width", fallback);
  const std::int64_t dx = std::max<std::int64_t>(1, std::int64_t{region.x1} - region.x0);
  const std::int64_t dy = std::max<std::int64_t>(1, std::int64_t{region.y1} - region.y0);
  const std::int64_t h = args.contains("height") ? support::int_arg(args, "height", 1)
                                                  : std::max<std::int64_t>(1, (w * dy + dx / 2) / dx);
  if (w > max_side || h > max_side) {
    return too_large("The image would be " + std::to_string(w) + " x " + std::to_string(h) + " pixels; at most " +
                     std::to_string(max_side) + " per side (give a smaller width or a height).");
  }
  return std::pair<int, int>{static_cast<int>(w), static_cast<int>(h)};
}

/// MCP-TOOL-004 unless `path` may be written (edit class), then the path checks.
diag::Status check_path(CallContext& ctx, const Json& args, std::string_view tool) {
  if (!args.contains("path")) {
    return diag::Done{};
  }
  if (!ctx.grant.allows(tools::ToolClass::edit, tool)) {
    return diag::make(codes::kClassNotGranted, "Writing the image to `path` makes " + std::string{tool} +
                                                   " an edit call, and the edit class is not granted.");
  }
  const std::string path = args.at("path").get<std::string>();
  if (diag::Status lexical = support::relative_path(path); !lexical.ok()) {
    return lexical;
  }
  return ctx.check_path ? ctx.check_path(path, true) : diag::Status{diag::Done{}};
}

/// The result: an image block, then the text of size and region.
ToolResult image_result(CallContext& ctx, const Json& args, std::string png, const db::Rect& region) {
  const auto size = png_size(png);
  if (!size) {
    return support::error(codes::kCommandFailed, "The renderer returned no PNG image.");
  }
  if (png.size() > limits(ctx).max_image_bytes) {
    return support::error(too_large("The PNG is " + std::to_string(png.size()) + " bytes; at most " +
                                    std::to_string(limits(ctx).max_image_bytes) + " (give a smaller size)."));
  }
  const cmd::CoordinateUnits units = support::units(ctx);
  Json structured{{"width", size->width}, {"height", size->height}, {"region", support::rect_json(region, units)},
                  {"bytes", png.size()}};
  if (args.contains("path")) {
    const std::string path = args.at("path").get<std::string>();
    if (ctx.files == nullptr) {
      return support::error(codes::kCommandFailed, "No project file system.");
    }
    if (diag::Status written = ctx.files->write_atomic(path, png); !written.ok()) {
      return support::error(codes::kCommandFailed, "Could not write " + path, {written.error()});
    }
    structured["path"] = path;
  }
  const Json r = structured["region"];
  std::string text = std::to_string(size->width) + " x " + std::to_string(size->height) + " pixels, region " +
                     r[0].get<std::string>() + " " + r[1].get<std::string>() + " " + r[2].get<std::string>() + " " +
                     r[3].get<std::string>() + " um";
  ToolResult out = support::result(std::move(text), std::move(structured));
  out.content.insert(out.content.begin(), tools::Content::make_image(std::move(png)));
  return out;
}

/// The styles the view export draws with: the session's, else Magic's null
/// display styles for the technology (as `plot svg`).
std::optional<display::StyleSet> export_styles(CallContext& ctx, bool magic_compat) {
  editor::EditorState& ed = *ctx.editor;
  if (ed.styles) {
    return ed.styles;
  }
  if (ctx.files == nullptr) {
    return std::nullopt;
  }
  return display::null_display_styles(*ctx.files, *ed.technology, ed.style_dirs, magic_compat);
}

/// The project's live magic-compat setting, as the undo recorder reads it
/// (the dispatcher points it at the project's settings).
bool magic_compat(const CallContext& ctx) {
  return ctx.editor == nullptr || !ctx.editor->undo_recorder || ctx.editor->undo_recorder->magic_compat();
}

diag::Outcome<display::SceneOptions> scene_options(CallContext& ctx, const Json& args, const db::Rect& region) {
  display::SceneOptions options;
  options.area = region;
  options.expanded = [](const db::CellUse&) { return true; };
  options.magic_compat = magic_compat(ctx);
  if (args.contains("layers")) {
    const auto types = support::layer_types(ctx, args.at("layers"));
    if (!types) {
      return types.error();
    }
    tech::TypeMask visible;
    for (const tech::TileType t : types.value()) {
      visible.set(t);
    }
    options.visible = visible;
  }
  return options;
}

ToolResult view_image(CallContext& ctx, const Json& args) {
  const auto ed = support::editor(ctx);
  if (!ed) {
    return support::error(ed.error());
  }
  if (diag::Status ok = check_path(ctx, args, "view_image"); !ok.ok()) {
    return support::error(ok.error());
  }
  const auto cell = image_cell(ctx, args);
  if (!cell) {
    return support::error(cell.error());
  }
  const auto region = image_region(ctx, args, *cell.value());
  const auto size = region ? image_size(ctx, args, region.value(), kDefaultWidth) : region.error();
  if (!size) {
    return support::error(size.error());
  }
  const auto options = scene_options(ctx, args, region.value());
  const std::optional<display::StyleSet> styles = options ? export_styles(ctx, magic_compat(ctx)) : std::nullopt;
  if (!options || !styles) {
    return support::error(!options ? options.error()
                                   : diag::make(codes::kCommandFailed, "The technology has no display styles."));
  }
  const auto scene = display::build_scene(*cell.value(), *ed.value()->technology, *styles, ed.value()->fonts,
                                          options.value());
  if (!scene) {
    return support::error(scene.error());
  }
  display::ExportOptions export_options;
  export_options.width = size.value().first;
  export_options.height = size.value().second;
  export_options.view = view::ViewMapping::fit(view::ScreenRect{0, 0, size.value().first - 1, size.value().second - 1},
                                               region.value());
  std::ostringstream png;
  if (diag::Status written = display::export_png(scene.value(), export_options, png); !written.ok()) {
    return support::error(written.error());
  }
  return image_result(ctx, args, png.str(), region.value());
}

/// A name for the PPM `plot pnm` writes, unique in this process. The plot
/// command writes it relative to the working directory (the project's).
std::string plot_file() {
  static std::atomic<unsigned> next{0};
  return ".hefesto-mcp-plot-" + std::to_string(next.fetch_add(1)) + ".pnm";
}

/// Reads and removes the file `plot pnm` wrote.
std::optional<std::string> take_plot_file(const std::string& name) {
  std::ifstream in{name, std::ios::binary};
  if (!in) {
    return std::nullopt;
  }
  std::ostringstream data;
  data << in.rdbuf();
  in.close();
  std::error_code ignored;
  std::filesystem::remove(name, ignored);
  return data.str();
}

ToolResult plot_image(CallContext& ctx, const Json& args) {
  if (diag::Status ok = check_path(ctx, args, "plot_image"); !ok.ok()) {
    return support::error(ok.error());
  }
  const auto cell = support::window_cell(ctx, args);
  if (!cell) {
    return support::error(cell.error());
  }
  const auto region = image_region(ctx, args, *cell.value());
  const auto size = region ? image_size(ctx, args, region.value(), kDefaultPlotWidth) : region.error();
  if (!size) {
    return support::error(size.error());
  }
  const std::string file = plot_file();
  std::vector<std::string> words{"pnm", file, std::to_string(size.value().first)};
  if (args.contains("layers")) {
    words.push_back(joined(args.at("layers")));
  }
  support::Runner run{ctx};
  if (!run.run("box", support::box_args(region.value())) || !run.run("plot", std::move(words))) {
    (void)take_plot_file(file);
    return run.finish({});
  }
  const std::optional<std::string> ppm = take_plot_file(file);
  const auto max_side = static_cast<int>(limits(ctx).max_image_side);
  const std::optional<Rgb> rgb = ppm ? parse_ppm(*ppm, max_side) : std::nullopt;
  if (!rgb) {
    const diag::Diagnostic why =
        ppm ? too_large("plot pnm wrote an image over " + std::to_string(max_side) + " pixels per side, or no PPM.")
            : diag::make(codes::kCommandFailed, "plot pnm wrote no image (nothing to plot).");
    ToolResult r = support::error(why);
    for (const diag::Diagnostic& d : run.diagnostics()) {
      support::add_diagnostic(r, d);
    }
    return r;
  }
  auto png = encode_png(*rgb);
  if (!png) {
    return support::error(png.error());
  }
  ToolResult r = image_result(ctx, args, std::move(png.value()), region.value());
  for (const diag::Diagnostic& d : run.diagnostics()) {
    support::add_diagnostic(r, d);
  }
  return r;
}

ToolResult view3d_image(CallContext& ctx, const Json& args) {
  View3dRenderer renderer;
  {
    const std::lock_guard lock{renderer_mutex()};
    renderer = renderer_slot();
  }
  if (!renderer) {
    return support::error(codes::kNo3dRenderer, "No 3D renderer is available in this session (headless).");
  }
  if (diag::Status ok = check_path(ctx, args, "view3d_image"); !ok.ok()) {
    return support::error(ok.error());
  }
  const auto ed = support::editor(ctx);
  const auto cell = ed ? image_cell(ctx, args) : ed.error();
  if (!cell) {
    return support::error(cell.error());
  }
  const auto max_side = static_cast<std::int64_t>(limits(ctx).max_image_side);
  const std::int64_t w = support::int_arg(args, "width", kDefaultWidth);
  const std::int64_t h = support::int_arg(args, "height", kDefault3dHeight);
  if (w > max_side || h > max_side) {
    return support::error(too_large("At most " + std::to_string(max_side) + " pixels per side."));
  }
  auto png = renderer(*ed.value(), *cell.value(), static_cast<int>(w), static_cast<int>(h));
  if (!png) {
    return support::error(png.error());
  }
  return image_result(ctx, args, std::move(png.value()), cell.value()->bbox());
}

const std::map<std::string, tools::ToolFn, std::less<>>& functions() {
  static const std::map<std::string, tools::ToolFn, std::less<>> kFunctions = {
      {"view_image", view_image}, {"plot_image", plot_image}, {"view3d_image", view3d_image}};
  return kFunctions;
}

}  // namespace

void set_view3d_renderer(View3dRenderer renderer) {
  const std::lock_guard lock{renderer_mutex()};
  renderer_slot() = std::move(renderer);
}

void register_image_tools(tools::Registry& registry) {
  for (const catalogue::ToolSpec& spec : catalogue::image_specs()) {
    support::add(registry, spec, functions().at(spec.name));
  }
}

}  // namespace hefesto::mcp::image

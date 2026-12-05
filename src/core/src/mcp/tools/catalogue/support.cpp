// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared tool support (see support.hpp).
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/catalogue/support.hpp"

#include <algorithm>
#include <charconv>
#include <utility>

#include "hefesto/cmd/value.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/coordinate_units.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/args/decode.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/tcl_result_text.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/view/window.hpp"

namespace hefesto::mcp::support {

namespace {

diag::Diagnostic no_cell(std::string text) {
  return diag::make(codes::kNoSuchCell, std::move(text));
}

std::string command_text(const std::string& name, const std::vector<std::string>& args) {
  std::string text = name;
  for (const std::string& a : args) {
    text += ' ' + a;
  }
  return text;
}

}  // namespace

tools::ToolDescriptor descriptor(const catalogue::ToolSpec& spec) {
  tools::ToolDescriptor d;
  d.name = spec.name;
  d.title = spec.title;
  d.description = spec.description;
  d.cls = tools::parse_class(spec.cls).value_or(tools::ToolClass::read);
  d.input_schema = Json::parse(spec.input_schema);
  d.output_schema = Json::parse(spec.output_schema);
  d.annotations.destructive = spec.destructive;
  d.annotations.idempotent = spec.idempotent;
  d.commands = spec.commands;
  return d;
}

void add(tools::Registry& registry, const catalogue::ToolSpec& spec, tools::ToolFn fn) {
  // A refused spec is caught by the test that registers every tool.
  (void)registry.add(descriptor(spec), std::move(fn));
}

diag::Outcome<editor::EditorState*> editor(tools::CallContext& ctx) {
  if (ctx.editor == nullptr) {
    return diag::make(diag::codes::kCmdSession, "No editor session.");
  }
  return ctx.editor;
}

// --- Runner -----------------------------------------------------------------

bool Runner::run(std::string name, std::vector<std::string> args) {
  if (failed_) {
    return false;
  }
  const std::string typed = command_text(name, args);
  last_ = ctx_.run(std::move(name), std::move(args));
  diagnostics_.insert(diagnostics_.end(), last_.diagnostics.begin(), last_.diagnostics.end());
  if (!last_.ok()) {
    failed_ = true;
    failed_command_ = typed;
  }
  return !failed_;
}

std::string Runner::text() const {
  return tools::tcl_result_text(last_.value);
}

tools::ToolResult Runner::finish(std::string text, Json structured) const {
  if (failed_) {
    return tools::ToolResult::error(diag::make(codes::kCommandFailed, "Command `" + failed_command_ + "` failed."),
                                    diagnostics_);
  }
  std::string output;
  for (const diag::Diagnostic& d : diagnostics_) {
    if (d.severity == diag::Severity::info) {
      output += d.text + '\n';
    }
  }
  if (!output.empty()) {
    if (output.size() > catalogue::kMaxOutputText) {
      output.resize(catalogue::kMaxOutputText);  // the rest is in the diagnostics
    }
    structured["output"] = std::move(output);
  }
  tools::ToolResult r = tools::ToolResult::ok(std::move(text), std::move(structured));
  r.diagnostics = diagnostics_;
  return r;
}

tools::ToolResult Runner::finish_with_last(Json structured) const {
  return finish(failed_ ? std::string{} : text(), std::move(structured));
}

// --- results -----------------------------------------------------------------

tools::ToolResult result(std::string text, Json structured, std::vector<diag::Diagnostic> diagnostics) {
  tools::ToolResult r = tools::ToolResult::ok(std::move(text), std::move(structured));
  r.diagnostics = std::move(diagnostics);
  return r;
}

tools::ToolResult error(std::string_view code, std::string message, std::vector<diag::Diagnostic> extra) {
  return tools::ToolResult::error(diag::make(code, std::move(message)), std::move(extra));
}

tools::ToolResult error(diag::Diagnostic d) {
  return tools::ToolResult::error(std::move(d));
}

void set_text(tools::ToolResult& r, std::string text) {
  if (!r.content.empty() && r.content.front().kind == tools::Content::Kind::text) {
    r.content.front().text = std::move(text);
    return;
  }
  r.content.insert(r.content.begin(), tools::Content::make_text(std::move(text)));
}

void add_diagnostic(tools::ToolResult& r, diag::Diagnostic d) {
  r.diagnostics.push_back(std::move(d));
}

void add_resource_link(tools::ToolResult& r, std::string uri, std::string name, std::string mime_type) {
  r.content.push_back(tools::Content::make_link(std::move(uri), std::move(name), std::move(mime_type)));
}

// --- coordinates -------------------------------------------------------------

cmd::CoordinateUnits units(const tools::CallContext& ctx) {
  if (ctx.editor == nullptr || !ctx.editor->technology) {
    return {};
  }
  return editor::coordinate_units(*ctx.editor);
}

std::string um(std::int64_t iu, const cmd::CoordinateUnits& u) {
  return tools::format_microns(static_cast<db::Coord>(iu), u);
}

Json rect_json(const db::Rect& r, const cmd::CoordinateUnits& u) {
  return Json::array({um(r.x0, u), um(r.y0, u), um(r.x1, u), um(r.y1, u)});
}

std::string iu_arg(std::int64_t iu) {
  return std::to_string(iu) + "i";
}

std::vector<std::string> box_args(const db::Rect& r) {
  return {"values", iu_arg(r.x0), iu_arg(r.y0), iu_arg(r.x1), iu_arg(r.y1)};
}

diag::Outcome<db::Coord> length_arg(tools::CallContext& ctx, const Json& value) {
  return tools::decode_length(value, units(ctx));
}

diag::Outcome<db::Rect> rect_arg(tools::CallContext& ctx, const Json& value, bool allow_empty) {
  if (!allow_empty || !value.is_array() || value.size() != 4) {
    return tools::decode_rect(value, units(ctx));
  }
  // decode_rect refuses an empty rectangle: decode the two corners instead.
  const auto a = tools::decode_point(Json::array({value[0], value[1]}), units(ctx));
  const auto b = tools::decode_point(Json::array({value[2], value[3]}), units(ctx));
  if (!a || !b) {
    return !a ? a.error() : b.error();
  }
  return db::Rect{std::min(a.value().x, b.value().x), std::min(a.value().y, b.value().y),
                  std::max(a.value().x, b.value().x), std::max(a.value().y, b.value().y)};
}

diag::Outcome<db::Point> point_arg(tools::CallContext& ctx, const Json& value) {
  return tools::decode_point(value, units(ctx));
}

diag::Outcome<std::string> layer_arg(tools::CallContext& ctx, const Json& value) {
  if (ctx.editor == nullptr || !ctx.editor->technology) {
    return diag::make(codes::kUnknownLayer, "No technology is loaded.");
  }
  auto names = tools::decode_layers(value, *ctx.editor->technology);
  if (!names) {
    return names.error();
  }
  if (names.value().size() != 1) {
    return diag::make(codes::kUnknownLayer, "Exactly one layer is expected.");
  }
  return names.value().front();
}

diag::Outcome<std::vector<tech::TileType>> layer_types(tools::CallContext& ctx, const Json& names) {
  if (ctx.editor == nullptr || !ctx.editor->technology) {
    return diag::make(codes::kUnknownLayer, "No technology is loaded.");
  }
  const tech::Technology& t = *ctx.editor->technology;
  const auto decoded = tools::decode_layers(names, t);
  if (!decoded) {
    return decoded.error();
  }
  std::vector<tech::TileType> types;
  for (const std::string& name : decoded.value()) {
    const auto mask = t.parse_type_list(name);
    if (!mask) {
      return diag::make(codes::kUnknownLayer, "Unknown layer " + name);
    }
    for (std::size_t type = 0; type < tech::kMaxTileTypes; ++type) {
      if (mask.value().test(static_cast<tech::TileType>(type))) {
        types.push_back(static_cast<tech::TileType>(type));
      }
    }
  }
  return types;
}

// --- cells -------------------------------------------------------------------

diag::Outcome<db::CellDef*> edit_cell(tools::CallContext& ctx, const Json& args) {
  if (ctx.editor == nullptr || ctx.editor->edit_cell == nullptr) {
    return no_cell("There is no edit cell; call open_cell or edit_cell first.");
  }
  db::CellDef* def = ctx.editor->edit_cell;
  if (args.contains("cell") && args.at("cell") != def->name()) {
    return no_cell("Cell " + string_arg(args, "cell") + " is not the edit cell (" + def->name() +
                   "); call edit_cell first.");
  }
  return def;
}

diag::Outcome<db::CellDef*> find_cell(tools::CallContext& ctx, const Json& name) {
  if (ctx.editor == nullptr) {
    return no_cell("No editor session.");
  }
  const auto decoded = tools::decode_cell(name, &ctx.editor->cells);
  if (!decoded) {
    return decoded.error();
  }
  db::CellDef* def = ctx.editor->cells.find(decoded.value());
  if (def == nullptr || def->flags().internal) {
    return no_cell("No cell named " + decoded.value());
  }
  return def;
}

diag::Outcome<db::CellDef*> window_cell(tools::CallContext& ctx, const Json& args) {
  const view::LayoutWindow* w = ctx.editor != nullptr ? ctx.editor->windows.current() : nullptr;
  if (w == nullptr || w->root() == nullptr) {
    return no_cell("No cell is open in the layout window; call open_cell first.");
  }
  db::CellDef* root = w->root();
  if (args.contains("cell") && args.at("cell") != root->name()) {
    return no_cell("Cell " + string_arg(args, "cell") + " is not open in the layout window (" + root->name() +
                   "); call open_cell first.");
  }
  return root;
}

diag::Status relative_path(std::string_view path) {
  const auto refuse = [&] {
    return diag::make(codes::kPathOutsideSandbox,
                      "Path " + std::string{path} + " must be relative to the project folder, without `..`.");
  };
  if (path.empty() || path.front() == '/' || path.front() == '~' || path.find('\\') != std::string_view::npos) {
    return refuse();
  }
  std::size_t start = 0;
  while (start <= path.size()) {
    const std::size_t slash = std::min(path.find('/', start), path.size());
    if (path.substr(start, slash - start) == "..") {
      return refuse();
    }
    start = slash + 1;
  }
  return diag::Done{};
}

// --- pages -------------------------------------------------------------------

diag::Outcome<Page> page_arg(tools::CallContext& ctx, const Json& args, CursorKind kind) {
  const Limits defaults;
  const Limits& limits = ctx.limits != nullptr ? *ctx.limits : defaults;
  Page page;
  const auto limit = tools::decode_limit(args.contains("limit") ? args.at("limit") : Json(nullptr), limits);
  if (!limit) {
    return limit.error();
  }
  page.limit = limit.value();
  const auto cursor = tools::decode_cursor(args.contains("cursor") ? args.at("cursor") : Json(nullptr), kind);
  if (!cursor) {
    return cursor.error();
  }
  if (cursor.value()) {
    const std::string& key = cursor.value()->last_key;
    const auto [end, ec] = std::from_chars(key.data(), key.data() + key.size(), page.offset);
    if (ec != std::errc{} || end != key.data() + key.size()) {
      return diag::make(codes::kInvalidParams, "Invalid cursor.");
    }
  }
  return page;
}

std::optional<std::string> next_cursor(CursorKind kind, std::size_t next, std::size_t total) {
  if (next >= total) {
    return std::nullopt;
  }
  return Cursor{kind, std::to_string(next)}.encode();
}

WhyPage why_page(const cmd::Value& value, const Page& page) {
  WhyPage why;
  const auto* list = std::get_if<cmd::Value::List>(&value.data());
  if (list == nullptr) {
    return why;
  }
  why.groups = list->size() / 2;
  const std::size_t end = std::min(why.groups, page.offset + page.limit);
  for (std::size_t g = std::min(page.offset, end); g < end; ++g) {
    const cmd::Value& text = (*list)[2 * g];
    const cmd::Value& areas = (*list)[2 * g + 1];
    why.tcl.push_back(text);
    why.tcl.push_back(areas);
    why.errors.push_back(Json{{"why", tools::tcl_result_text(text)}, {"areas", value_strings(areas)}});
  }
  return why;
}

Json why_page_json(WhyPage& why, const Page& page, Json extra) {
  Json out = std::move(extra);
  out["errors"] = std::move(why.errors);
  const std::size_t next = std::min(why.groups, page.offset + page.limit);
  if (auto cursor = next_cursor(CursorKind::drc, next, why.groups)) {
    out["nextCursor"] = *cursor;
  }
  return out;
}

// --- arguments ---------------------------------------------------------------

std::string string_arg(const Json& args, std::string_view key, std::string fallback) {
  const auto it = args.find(std::string{key});
  return it != args.end() && it->is_string() ? it->get<std::string>() : std::move(fallback);
}

std::int64_t int_arg(const Json& args, std::string_view key, std::int64_t fallback) {
  const auto it = args.find(std::string{key});
  if (it == args.end()) {
    return fallback;
  }
  return number_as_int64(*it).value_or(fallback);
}

std::string tcl_list(const std::vector<std::string>& items) {
  cmd::Value::List list(items.begin(), items.end());
  return tools::tcl_result_text(cmd::Value{std::move(list)});
}

std::vector<std::string> value_strings(const cmd::Value& value) {
  std::vector<std::string> out;
  if (const auto* list = std::get_if<cmd::Value::List>(&value.data())) {
    for (const cmd::Value& v : *list) {
      out.push_back(tools::tcl_result_text(v));
    }
  } else if (!value.is_none()) {
    out.push_back(tools::tcl_result_text(value));
  }
  return out;
}

}  // namespace hefesto::mcp::support

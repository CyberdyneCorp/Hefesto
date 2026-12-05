// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `read` tools (design D9). Each runs the commands of its equivalent
// script through CallContext::run (origin `agent`) where one exists, so the
// first text block is that script's Tcl result (Q-AGENT-16); the structured
// content is the typed view of the same data.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/value.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/read/read_tools.hpp"
#include "hefesto/mcp/tools/read/region.hpp"
#include "hefesto/mcp/tools/read/rule_table.hpp"
#include "hefesto/mcp/tools/tcl_result_text.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::mcp::read {

namespace {

using tools::CallContext;
using tools::ToolResult;

diag::Diagnostic warning(std::string_view code, std::string text) {
  diag::Diagnostic d = diag::make(code, std::move(text));
  d.severity = diag::Severity::warning;
  return d;
}

/// Items [begin, end) of a listing page and the cursor of the next page.
struct Slice {
  std::size_t begin = 0;
  std::size_t end = 0;
  std::optional<std::string> next;
};

Slice slice(const support::Page& page, std::size_t total, CursorKind kind) {
  Slice s;
  s.begin = std::min(page.offset, total);
  s.end = std::min(s.begin + page.limit, total);
  s.next = support::next_cursor(kind, s.end, total);
  return s;
}

ToolResult session_info(CallContext& ctx, const Json&) {
  support::Runner run{ctx};
  const std::vector<std::pair<const char*, std::vector<std::string>>> commands = {
      {"cell", {"cellname", "list", "self"}}, {"technology", {"tech", "name"}}, {"units", {"units"}}};
  std::string text;
  Json out = Json::object();
  for (const auto& [key, words] : commands) {
    if (!run.run(words.front(), std::vector<std::string>(words.begin() + 1, words.end()))) {
      return run.finish({});
    }
    text += (text.empty() && out.empty() ? "" : "\n") + run.text();
    out[key] = run.text();
  }
  if (ctx.editor != nullptr && ctx.editor->box && ctx.editor->box_root != nullptr) {
    out["box"] = support::rect_json(*ctx.editor->box, support::units(ctx));
  }
  return run.finish(std::move(text), std::move(out));
}

ToolResult list_cells(CallContext& ctx, const Json& args) {
  const auto page = support::page_arg(ctx, args, CursorKind::cells);
  if (!page) {
    return support::error(page.error());
  }
  support::Runner run{ctx};
  if (!run.run("cellname", {"list", "allcells"})) {
    return run.finish({});
  }
  const std::vector<std::string> names = support::value_strings(run.value());
  const Slice s = slice(page.value(), names.size(), CursorKind::cells);
  std::vector<std::string> cells(names.begin() + static_cast<std::ptrdiff_t>(s.begin),
                                 names.begin() + static_cast<std::ptrdiff_t>(s.end));
  Json out{{"cells", cells}};
  if (s.next) {
    out["nextCursor"] = *s.next;
  }
  return run.finish(support::tcl_list(cells), std::move(out));
}

/// The `bbox ... ports ... children ...` dict text of cell_info, as its
/// equivalent script prints it (Q-AGENT-44): the bbox as `box values` gives
/// it after `select top cell` (internal units) and one name per port index in
/// index order (`port first`, `port <i> next`); structuredContent has µm.
std::string cell_dict(const db::CellDef& def, const cmd::Value& children) {
  const db::Rect& b = def.bbox();
  cmd::Value::List bbox{std::to_string(b.x0), std::to_string(b.y0), std::to_string(b.x1), std::to_string(b.y1)};
  std::map<std::uint32_t, std::string> by_index;
  for (const db::Label& l : def.labels()) {
    if (l.is_port()) {
      by_index.try_emplace(l.port_index, l.text);
    }
  }
  cmd::Value::List ports;
  for (const auto& [index, name] : by_index) {
    ports.emplace_back(name);
  }
  const cmd::Value dict{cmd::Value::List{"bbox", cmd::Value{std::move(bbox)}, "ports", cmd::Value{std::move(ports)},
                                         "children", children}};
  return tools::tcl_result_text(dict);
}

ToolResult cell_info(CallContext& ctx, const Json& args) {
  const auto def = support::find_cell(ctx, args.at("cell"));
  if (!def) {
    return support::error(def.error());
  }
  support::Runner run{ctx};
  if (!run.run("cellname", {"list", "children", def.value()->name()})) {
    return run.finish({});
  }
  Json info = cell_json(*ctx.editor, *def.value(), support::units(ctx));
  info["children"] = support::value_strings(run.value());
  std::string text = cell_dict(*def.value(), run.value());
  return run.finish(std::move(text), std::move(info));
}

/// `hierarchy`: `cellname list children` applied recursively.
struct HierarchyWalk {
  support::Runner& run;
  std::size_t budget = catalogue::kMaxPage;
  bool cut = false;

  Json edges = Json::array();

  std::optional<cmd::Value> node(const std::string& cell, std::int64_t depth, std::int64_t level = 1) {
    if (depth <= 0) {
      return cmd::Value{cell};
    }
    if (!run.run("cellname", {"list", "children", cell})) {
      return std::nullopt;
    }
    cmd::Value::List list{cell};
    for (const std::string& child : support::value_strings(run.value())) {
      if (budget == 0) {
        cut = true;
        break;
      }
      --budget;
      edges.push_back(Json{{"parent", cell}, {"child", child}, {"depth", level}});
      auto v = node(child, depth - 1, level + 1);
      if (!v) {
        return std::nullopt;
      }
      list.push_back(std::move(*v));
    }
    return cmd::Value{std::move(list)};
  }
};

ToolResult hierarchy(CallContext& ctx, const Json& args) {
  const auto def = support::find_cell(ctx, args.at("cell"));
  if (!def) {
    return support::error(def.error());
  }
  support::Runner run{ctx};
  HierarchyWalk walk{run};
  const std::string& name = def.value()->name();
  const auto value = walk.node(name, support::int_arg(args, "depth", 8));
  if (!value) {
    return run.finish({});
  }
  ToolResult r = run.finish(tools::tcl_result_text(*value), Json{{"cell", name}, {"edges", std::move(walk.edges)}});
  if (walk.cut) {
    support::add_diagnostic(r, warning(codes::kResultCut, "The hierarchy is cut after 10000 cells."));
  }
  return r;
}

ToolResult list_layers(CallContext& ctx, const Json& args) {
  const auto page = support::page_arg(ctx, args, CursorKind::other);
  if (!page) {
    return support::error(page.error());
  }
  support::Runner run{ctx};
  if (!run.run("tech", {"layers", "*"})) {
    return run.finish({});
  }
  const Json all = layers_json(*ctx.editor);
  const Slice s = slice(page.value(), all.size(), CursorKind::other);
  Json out{{"layers", Json(all.begin() + static_cast<std::ptrdiff_t>(s.begin),
                           all.begin() + static_cast<std::ptrdiff_t>(s.end))}};
  if (s.next) {
    out["nextCursor"] = *s.next;
  }
  return run.finish_with_last(std::move(out));
}

ToolResult tech_rules(CallContext& ctx, const Json& args) {
  if (ctx.editor == nullptr || !ctx.editor->technology || !ctx.editor->drc.rules) {
    return support::error(codes::kCommandFailed, "No DRC style is loaded.");
  }
  std::vector<tech::TileType> types;
  if (args.contains("layers")) {
    auto decoded = support::layer_types(ctx, args.at("layers"));
    if (!decoded) {
      return support::error(decoded.error());
    }
    types = std::move(decoded.value());
  }
  const RuleTable table = compile_rule_table(*ctx.editor->drc.rules, *ctx.editor->technology, types);
  return support::result(rule_table_tsv(table, support::units(ctx)), rules_json(*ctx.editor, types));
}

ToolResult get_selection(CallContext& ctx, const Json&) {
  support::Runner run{ctx};
  if (!run.run("what", {"-list"})) {
    return run.finish({});
  }
  return run.finish_with_last(Json{{"selection", support::value_strings(run.value())}});
}

/// `drc listall why`'s value as [{why, areas}] (areas as their Tcl texts).
/// Restores the box when a read tool that had to move it ends.
class BoxKeeper {
 public:
  explicit BoxKeeper(editor::EditorState& editor) : editor_(editor), box_(editor.box), root_(editor.box_root) {}
  ~BoxKeeper() {
    editor_.box = box_;
    editor_.box_root = root_;
  }
  BoxKeeper(const BoxKeeper&) = delete;
  BoxKeeper& operator=(const BoxKeeper&) = delete;

 private:
  editor::EditorState& editor_;
  std::optional<db::Rect> box_;
  db::CellDef* root_;
};

ToolResult drc_why(CallContext& ctx, const Json& args) {
  const auto root = support::window_cell(ctx, args);
  if (!root) {
    return support::error(root.error());
  }
  const auto region = support::rect_arg(ctx, args.at("region"));
  if (!region) {
    return support::error(region.error());
  }
  const auto page = support::page_arg(ctx, args, CursorKind::drc);
  if (!page) {
    return support::error(page.error());
  }
  const BoxKeeper keep{*ctx.editor};
  support::Runner run{ctx};
  if (!run.run("box", support::box_args(region.value())) || !run.run("drc", {"listall", "why"})) {
    return run.finish({});
  }
  // Paged by why-text group as drc_check is (Q-AGENT-60); one page of the
  // default size is the whole `drc listall why` result.
  support::WhyPage why = support::why_page(run.value(), page.value());
  Json out = support::why_page_json(why, page.value());
  ToolResult r = run.finish(tools::tcl_result_text(cmd::Value{std::move(why.tcl)}), std::move(out));
  r.rest_uri = "hefesto://drc/" + root.value()->name();
  return r;
}

ToolResult drc_count(CallContext& ctx, const Json& args) {
  const auto root = support::window_cell(ctx, args);
  if (!root) {
    return support::error(root.error());
  }
  support::Runner run{ctx};
  if (!run.run("drc", {"list", "count", "total"})) {
    return run.finish({});
  }
  const auto* n = std::get_if<std::int64_t>(&run.value().data());
  return run.finish_with_last(Json{{"count", n != nullptr ? *n : 0}});
}

const std::map<std::string, tools::ToolFn, std::less<>>& functions() {
  static const std::map<std::string, tools::ToolFn, std::less<>> kFunctions = {
      {"session_info", session_info}, {"list_cells", list_cells},     {"cell_info", cell_info},
      {"hierarchy", hierarchy},       {"list_layers", list_layers},   {"tech_rules", tech_rules},
      {"query_region", query_region}, {"list_labels", list_labels},   {"get_selection", get_selection},
      {"drc_why", drc_why},           {"drc_count", drc_count},
  };
  return kFunctions;
}

}  // namespace

void register_read_tools(tools::Registry& registry) {
  for (const catalogue::ToolSpec& spec : catalogue::read_specs()) {
    support::add(registry, spec, functions().at(spec.name));
  }
}

}  // namespace hefesto::mcp::read

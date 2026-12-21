// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// drc_check and extract (see run_tools.hpp); the registration of every run
// tool, and what the round-3 tools share with these (run_internal.hpp).
// Owner: TOOLS round 1; RUN-RES round 2 (openspec/changes/m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/run/run_tools.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "hefesto/cmd/value.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/drc/types.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/tcl_result_text.hpp"
#include "mcp/tools/run/run_internal.hpp"

namespace hefesto::mcp::run {

namespace detail {

void progress(tools::CallContext& ctx, double step, double total, const char* message) {
  if (ctx.progress != nullptr) {
    ctx.progress->report(step, total, message);
  }
}

bool attach_file_text(tools::CallContext& ctx, tools::ToolResult& r, const std::string& path, std::size_t max,
                      const char* what) {
  if (ctx.files == nullptr) {
    r = support::error(codes::kCommandFailed, "No project file system.");
    return false;
  }
  auto read = ctx.files->read(path);
  if (!read) {
    r = support::error(codes::kCommandFailed, std::string{"The command wrote no "} + path, {read.error()});
    return false;
  }
  std::string text = std::move(read.value());
  const std::size_t bytes = text.size();
  const bool cut = bytes > max;
  r.structured["bytes"] = bytes;
  r.structured["truncated"] = cut;
  if (cut) {
    text.resize(tools::utf8_prefix(text, max));
    diag::Diagnostic cut_note = diag::make(codes::kResultCut, std::string{"The "} + what + " is " +
                                                                  std::to_string(bytes) + " bytes; the first " +
                                                                  std::to_string(max) + " are inline, the rest is in " +
                                                                  path);
    cut_note.severity = diag::Severity::warning;
    support::add_diagnostic(r, std::move(cut_note));
  }
  support::set_text(r, std::move(text));
  if (cut && ctx.file_uri) {
    support::add_resource_link(r, ctx.file_uri(path), path, "text/plain");
  }
  return true;
}

}  // namespace detail

namespace {

using detail::progress;
using tools::CallContext;
using tools::ToolResult;

void progress(CallContext& ctx, double step, const char* message) {
  progress(ctx, step, 4.0, message);
}

/// drc_check's region without `region` (Q-AGENT-47): the cell's bounding
/// box grown by the loaded DRC style's halo (its largest rule distance), so
/// the markers of shapes on the cell's edge, which lie outside the bounding
/// box, are listed as well as counted. The equivalent script is
/// `select top cell; box grow c <halo>i`.
db::Rect default_region(const CallContext& ctx, const db::CellDef& cell) {
  const bool has_style = ctx.editor != nullptr && ctx.editor->drc.rules != nullptr;
  const db::Coord halo = has_style ? ctx.editor->drc.rules->halo().value : 0;
  return db::expand(cell.bbox(), halo);
}

ToolResult drc_check(CallContext& ctx, const Json& args) {
  const auto root = support::window_cell(ctx, args);
  if (!root) {
    return support::error(root.error());
  }
  db::Rect region = default_region(ctx, *root.value());
  if (args.contains("region")) {
    const auto r = support::rect_arg(ctx, args.at("region"));
    if (!r) {
      return support::error(r.error());
    }
    region = r.value();
  }
  const auto page = support::page_arg(ctx, args, CursorKind::drc);
  if (!page) {
    return support::error(page.error());
  }
  support::Runner run{ctx};
  // Progress is reported after each command that succeeded.
  const auto step = [&](std::vector<std::string> words, double done, const char* message) {
    if (!run.run("drc", std::move(words))) {
      return false;
    }
    progress(ctx, done, message);
    return true;
  };
  if (!run.run("box", support::box_args(region)) || !step({"check"}, 1, "drc check") ||
      !step({"catchup"}, 2, "drc catchup") || !step({"list", "count", "total"}, 3, "drc count")) {
    return run.finish({});
  }
  const auto* n = std::get_if<std::int64_t>(&run.value().data());
  const std::int64_t count = n != nullptr ? *n : 0;
  if (!run.run("drc", {"listall", "why"})) {
    return run.finish({});
  }
  support::WhyPage why = support::why_page(run.value(), page.value());
  Json out = support::why_page_json(why, page.value(), Json{{"count", count}});
  ToolResult r = run.finish(tools::tcl_result_text(cmd::Value{std::move(why.tcl)}), std::move(out));
  r.rest_uri = "hefesto://drc/" + root.value()->name();
  return r;
}

/// `ext2spice <option> <value>` words of the `options` argument, in a fixed order.
std::vector<std::vector<std::string>> spice_options(const Json& options) {
  std::vector<std::vector<std::string>> out;
  const auto on_off = [](const Json& v) { return v.get<bool>() ? std::string{"on"} : std::string{"off"}; };
  if (options.value("lvs", false)) {
    out.push_back({"lvs"});
  }
  if (options.contains("format")) {
    out.push_back({"format", options.at("format").get<std::string>()});
  }
  for (const char* key : {"hierarchy", "scale", "subcircuits"}) {
    if (options.contains(key)) {
      out.push_back({key, on_off(options.at(key))});
    }
  }
  for (const char* key : {"cthresh", "rthresh"}) {
    if (options.contains(key)) {
      out.push_back({key, number_text(options.at(key)).value_or("0")});
    }
  }
  return out;
}

ToolResult extract(CallContext& ctx, const Json& args) {
  const auto root = support::window_cell(ctx, args);
  if (!root) {
    return support::error(root.error());
  }
  support::Runner run{ctx};
  if (!run.run("extract", {"all"})) {
    return run.finish({});
  }
  progress(ctx, 2, "extract all");
  if (support::string_arg(args, "netlist", "spice") == "none") {
    return run.finish_with_last();
  }
  for (std::vector<std::string> words : spice_options(args.value("options", Json::object()))) {
    if (!run.run("ext2spice", std::move(words))) {
      return run.finish({});
    }
  }
  if (!run.run("ext2spice")) {
    return run.finish({});
  }
  progress(ctx, 3, "ext2spice");
  const std::string path = root.value()->name() + ".spice";
  ToolResult r = run.finish({}, Json{{"netlist_path", path}});
  (void)detail::attach_file_text(ctx, r, path, catalogue::kMaxInlineNetlist, "netlist");
  return r;
}

const std::map<std::string, tools::ToolFn, std::less<>>& functions() {
  static const std::map<std::string, tools::ToolFn, std::less<>> kFunctions = {
      {"drc_check", drc_check},     {"extract", extract},         {"lvs", detail::lvs},
      {"simulate", detail::simulate}, {"route", detail::route}, {"place_block", detail::place_block}};
  return kFunctions;
}

}  // namespace

void register_run_tools(tools::Registry& registry) {
  for (const catalogue::ToolSpec& spec : catalogue::run_specs()) {
    support::add(registry, spec, functions().at(spec.name));
  }
}

}  // namespace hefesto::mcp::run

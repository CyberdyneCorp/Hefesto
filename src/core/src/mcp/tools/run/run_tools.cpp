// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// drc_check and extract (see run_tools.hpp).
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/run/run_tools.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "hefesto/cmd/value.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/tcl_result_text.hpp"

namespace hefesto::mcp::run {

namespace {

using tools::CallContext;
using tools::ToolResult;

/// One page of `drc listall why`'s value (pairs of why-text and area list).
struct WhyPage {
  cmd::Value::List tcl;
  Json errors = Json::array();
  std::size_t groups = 0;
};

WhyPage why_page(const cmd::Value& value, std::size_t offset, std::size_t limit) {
  WhyPage page;
  const auto* list = std::get_if<cmd::Value::List>(&value.data());
  if (list == nullptr) {
    return page;
  }
  page.groups = list->size() / 2;
  const std::size_t end = std::min(page.groups, offset + limit);
  for (std::size_t g = std::min(offset, end); g < end; ++g) {
    const cmd::Value& why = (*list)[2 * g];
    const cmd::Value& areas = (*list)[2 * g + 1];
    page.tcl.push_back(why);
    page.tcl.push_back(areas);
    Json rects = Json::array();
    if (const auto* a = std::get_if<cmd::Value::List>(&areas.data())) {
      for (const cmd::Value& r : *a) {
        rects.push_back(tools::tcl_result_text(r));
      }
    }
    page.errors.push_back(Json{{"why", tools::tcl_result_text(why)}, {"areas", std::move(rects)}});
  }
  return page;
}

void progress(CallContext& ctx, double step, const char* message) {
  if (ctx.progress != nullptr) {
    ctx.progress->report(step, 4.0, message);
  }
}

ToolResult drc_check(CallContext& ctx, const Json& args) {
  const auto root = support::window_cell(ctx, args);
  if (!root) {
    return support::error(root.error());
  }
  db::Rect region = root.value()->bbox();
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
  WhyPage why = why_page(run.value(), page.value().offset, page.value().limit);
  Json out{{"count", count}, {"errors", std::move(why.errors)}};
  const std::size_t next = std::min(why.groups, page.value().offset + page.value().limit);
  if (auto cursor = support::next_cursor(CursorKind::drc, next, why.groups)) {
    out["nextCursor"] = *cursor;
  }
  return run.finish(tools::tcl_result_text(cmd::Value{std::move(why.tcl)}), std::move(out));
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
  if (ctx.files == nullptr) {
    return support::error(codes::kCommandFailed, "No project file system.");
  }
  auto netlist = ctx.files->read(path);
  if (!netlist) {
    return support::error(codes::kCommandFailed, "ext2spice wrote no " + path, {netlist.error()});
  }
  std::string text = std::move(netlist.value());
  const std::size_t bytes = text.size();
  const bool cut = bytes > catalogue::kMaxInlineNetlist;
  ToolResult r = run.finish({}, Json{{"netlist_path", path}, {"bytes", bytes}, {"truncated", cut}});
  if (cut) {
    text.resize(catalogue::kMaxInlineNetlist);
    diag::Diagnostic cut_note = diag::make(codes::kResultCut, "The netlist is " + std::to_string(bytes) +
                                                                  " bytes; the first 1 MiB is inline, the rest is in " +
                                                                  path);
    cut_note.severity = diag::Severity::warning;
    support::add_diagnostic(r, std::move(cut_note));
  }
  support::set_text(r, std::move(text));
  if (cut) {
    support::add_resource_link(r, "file:" + path, path, "text/plain");
  }
  return r;
}

const std::map<std::string, tools::ToolFn, std::less<>>& functions() {
  static const std::map<std::string, tools::ToolFn, std::less<>> kFunctions = {{"drc_check", drc_check},
                                                                                {"extract", extract}};
  return kFunctions;
}

}  // namespace

void register_run_tools(tools::Registry& registry) {
  for (const catalogue::ToolSpec& spec : catalogue::run_specs()) {
    support::add(registry, spec, functions().at(spec.name));
  }
}

}  // namespace hefesto::mcp::run

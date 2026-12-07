// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `route` and `place_block` tools (capability agent-mcp-server "Tool
// catalogue", "Tool results equal script results"; design D9; tasks 13.3,
// 13.4): `iroute route` of capability router-maze-iroute and `block place`
// of capability digital-flow-mixed-signal, through the command API only
// (no router or digital header is included). Points and rectangles are
// decoded exactly (Q-AGENT-15) and passed as `<iu>i`, so the command reads
// the same internal units; `block place` takes microns, so its point is
// written back as exact micron decimals.
//
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "mcp/tools/run/run_internal.hpp"

namespace hefesto::mcp::run::detail {

namespace {

using tools::CallContext;
using tools::ToolResult;

std::string joined(const Json& layers) {
  std::string out;
  for (const Json& l : layers) {
    out += (out.empty() ? "" : ",") + l.get<std::string>();
  }
  return out;
}

/// `-sPoint x y` or `-sLabel name`; nullopt with `error` set otherwise.
diag::Outcome<std::vector<std::string>> start_words(CallContext& ctx, const Json& from) {
  if (from.contains("point") == from.contains("label")) {
    return diag::make(codes::kSchemaMismatch, "`from` needs exactly one of `point` and `label`.");
  }
  if (from.contains("label")) {
    return std::vector<std::string>{"-sLabel", from.at("label").get<std::string>()};
  }
  const auto p = support::point_arg(ctx, from.at("point"));
  if (!p) {
    return p.error();
  }
  return std::vector<std::string>{"-sPoint", support::iu_arg(p.value().x), support::iu_arg(p.value().y)};
}

/// `-dRect x1 y1 x2 y2` or `-dLabel name`.
diag::Outcome<std::vector<std::string>> dest_words(CallContext& ctx, const Json& to) {
  if (to.contains("rect") == to.contains("label")) {
    return diag::make(codes::kSchemaMismatch, "`to` needs exactly one of `rect` and `label`.");
  }
  if (to.contains("label")) {
    return std::vector<std::string>{"-dLabel", to.at("label").get<std::string>()};
  }
  const auto r = support::rect_arg(ctx, to.at("rect"), true);
  if (!r) {
    return r.error();
  }
  std::vector<std::string> words{"-dRect"};
  for (const db::Coord c : {r.value().x0, r.value().y0, r.value().x1, r.value().y1}) {
    words.push_back(support::iu_arg(c));
  }
  return words;
}

}  // namespace

ToolResult route(CallContext& ctx, const Json& args) {
  const auto root = support::window_cell(ctx, args);
  if (!root) {
    return support::error(root.error());
  }
  auto start = start_words(ctx, args.at("from"));
  if (!start) {
    return support::error(start.error());
  }
  auto dest = dest_words(ctx, args.at("to"));
  if (!dest) {
    return support::error(dest.error());
  }
  std::vector<std::string> words{"route"};
  words.insert(words.end(), start.value().begin(), start.value().end());
  words.insert(words.end(), dest.value().begin(), dest.value().end());
  if (args.contains("start_layers")) {
    words.insert(words.end(), {"-sLayers", joined(args.at("start_layers"))});
  }
  if (args.contains("dest_layers")) {
    words.insert(words.end(), {"-dLayers", joined(args.at("dest_layers"))});
  }
  support::Runner run{ctx};
  progress(ctx, 0, 1, "iroute route");
  if (!run.run("iroute", std::move(words))) {
    return run.finish({});
  }
  ToolResult r = run.finish_with_last(Json{{"result", run.text()}});
  if (!r.is_error) {
    r.cells_changed.push_back(root.value()->name());
  }
  return r;
}

ToolResult place_block(CallContext& ctx, const Json& args) {
  const auto cell = support::edit_cell(ctx, args);
  if (!cell) {
    return support::error(cell.error());
  }
  const auto at = support::point_arg(ctx, args.at("at"));
  if (!at) {
    return support::error(at.error());
  }
  const cmd::CoordinateUnits units = support::units(ctx);
  std::vector<std::string> words{"place", args.at("block").get<std::string>(), support::um(at.value().x, units),
                                 support::um(at.value().y, units)};
  if (args.contains("orientation")) {
    words.push_back(args.at("orientation").get<std::string>());
  }
  if (args.contains("name")) {
    words.insert(words.end(), {"-name", args.at("name").get<std::string>()});
  }
  support::Runner run{ctx};
  if (!run.run("block", std::move(words))) {
    return run.finish({});
  }
  ToolResult r = run.finish_with_last(Json{{"instance", run.text()}});
  if (!r.is_error) {
    r.cells_changed.push_back(cell.value()->name());
  }
  return r;
}

}  // namespace hefesto::mcp::run::detail

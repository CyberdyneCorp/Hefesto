// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `lvs` tool (capability agent-mcp-server "Tool catalogue", "Tool
// results equal script results", "Resources"; design D9; task 13.1): the
// `lvs` command of capability lvs-command, through the command API only,
// in its `-layout` form with the `-list` result (lvs-reports "Structured
// list result"). The tool reads nothing of the LVS area but that result:
// each pair's match flag is derived from its keys, and the summary is
// recorded in the session's ResultStore for hefesto://lvs/<cell>.
//
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/value.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/mcp/resources/results.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/run/run_tools.hpp"
#include "hefesto/mcp/tools/tcl_result_text.hpp"
#include "mcp/tools/run/run_internal.hpp"

namespace hefesto::mcp::run::detail {

namespace {

using tools::CallContext;
using tools::ToolResult;

const cmd::Value::List* as_list(const cmd::Value& value) {
  return std::get_if<cmd::Value::List>(&value.data());
}

/// The value of `key` in a key/value list, or nullptr.
const cmd::Value* lookup(const cmd::Value::List& pairs, std::string_view key) {
  for (std::size_t i = 0; i + 1 < pairs.size(); i += 2) {
    if (pairs[i].to_string() == key) {
      return &pairs[i + 1];
    }
  }
  return nullptr;
}

/// True when the value is absent or an empty list.
bool empty_or_absent(const cmd::Value* value) {
  if (value == nullptr) {
    return true;
  }
  const auto* list = as_list(*value);
  return list != nullptr ? list->empty() : value->to_string().empty();
}

/// True when the value is absent or a two-element list of equal sides
/// (`nets {n1 n2}`, `devices {{...} {...}}`).
bool sides_equal(const cmd::Value* value) {
  if (value == nullptr) {
    return true;
  }
  const auto* list = as_list(*value);
  return list != nullptr && list->size() == 2 && tools::tcl_result_text((*list)[0]) ==
                                                     tools::tcl_result_text((*list)[1]);
}

std::string pair_name(const cmd::Value::List& pairs) {
  const cmd::Value* name = lookup(pairs, "name");
  return name != nullptr ? tools::tcl_result_text(*name) : std::string{};
}

/// The command words of the call (design D9).
std::vector<std::string> lvs_words(const Json& args) {
  std::vector<std::string> netlist{args.at("netlist").get<std::string>()};
  if (args.contains("netlist_cell")) {
    netlist.push_back(args.at("netlist_cell").get<std::string>());
  }
  std::vector<std::string> words{"-layout", args.at("layout_cell").get<std::string>(), support::tcl_list(netlist)};
  if (args.contains("setup")) {
    words.push_back(args.at("setup").get<std::string>());
  }
  if (args.value("blackbox", false)) {
    words.emplace_back("-blackbox");
  }
  words.emplace_back("-list");
  return words;
}

}  // namespace

}  // namespace hefesto::mcp::run::detail

namespace hefesto::mcp::run {

bool lvs_pair_matches(const cmd::Value& pair) {
  using detail::as_list;
  using detail::empty_or_absent;
  using detail::lookup;
  using detail::sides_equal;
  const auto* pairs = as_list(pair);
  if (pairs == nullptr) {
    return false;
  }
  return empty_or_absent(lookup(*pairs, "badnets")) && empty_or_absent(lookup(*pairs, "badelements")) &&
         lookup(*pairs, "properties") == nullptr && sides_equal(lookup(*pairs, "nets")) &&
         sides_equal(lookup(*pairs, "devices"));
}

}  // namespace hefesto::mcp::run

namespace hefesto::mcp::run::detail {

ToolResult lvs(CallContext& ctx, const Json& args) {
  const auto cell = support::find_cell(ctx, args.at("layout_cell"));
  if (!cell) {
    return support::error(cell.error());
  }
  support::Runner run{ctx};
  progress(ctx, 0, 2, "lvs");
  if (!run.run("lvs", lvs_words(args))) {
    return run.finish({});
  }
  progress(ctx, 1, 2, "lvs done");
  Json pairs = Json::array();
  bool match = true;
  if (const auto* list = as_list(run.value())) {
    for (const cmd::Value& pair : *list) {
      const bool ok = lvs_pair_matches(pair);
      match = match && ok;
      const auto* kv = as_list(pair);
      pairs.push_back(Json{{"name", kv != nullptr ? pair_name(*kv) : std::string{}},
                           {"match", ok},
                           {"result", tools::tcl_result_text(pair)}});
    }
  }
  match = match && !pairs.empty();
  Json out{{"match", match}, {"pairs", pairs}};
  if (resources::ResultStore* store = ctx.editor != nullptr ? resources::ResultStore::of(*ctx.editor) : nullptr) {
    Json summary{{"layout_cell", args.at("layout_cell")}, {"netlist", args.at("netlist")}, {"match", match},
                 {"pairs", pairs}};
    if (args.contains("netlist_cell")) {
      summary["netlist_cell"] = args.at("netlist_cell");
    }
    store->record_lvs(cell.value()->name(), std::move(summary));
  }
  return run.finish_with_last(std::move(out));
}

}  // namespace hefesto::mcp::run::detail

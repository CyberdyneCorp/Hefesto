// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `simulate` tool (capability agent-mcp-server "Tool catalogue", "Tool
// results equal script results", "Cancellation, time limits and progress";
// design D9; task 13.2): the `sim` command of capability
// simulation-command, through the command API only. Every source,
// analysis and measure is a list of words passed as the command's
// arguments, never evaluated as Tcl. The vectors are exported as CSV and
// returned like extract's netlist: inline up to 1 MiB, the rest by link.
// `sim run -wait` watches the session's interrupt flag, which the call's
// cancel signal raises.
//
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"
#include "hefesto/mcp/tools/tcl_result_text.hpp"
#include "mcp/tools/run/run_internal.hpp"

namespace hefesto::mcp::run::detail {

namespace {

using tools::CallContext;
using tools::ToolResult;

constexpr double kSteps = 5;

std::vector<std::string> strings(const Json& words) {
  std::vector<std::string> out;
  for (const Json& w : words) {
    out.push_back(w.get<std::string>());
  }
  return out;
}

/// `sim <option> <words...>`.
bool sim(support::Runner& run, std::vector<std::string> words) {
  return run.run("sim", std::move(words));
}

/// The DUT line: `dut netlist <file> <subckt>` or `dut layout <cell> [-parasitics <p>]`.
std::optional<std::vector<std::string>> dut_words(const Json& args) {
  if (args.contains("netlist") == args.contains("layout_cell")) {
    return std::nullopt;
  }
  if (args.contains("netlist")) {
    return std::vector<std::string>{"dut", "netlist", args.at("netlist").get<std::string>(),
                                    support::string_arg(args, "subckt")};
  }
  std::vector<std::string> words{"dut", "layout", args.at("layout_cell").get<std::string>()};
  if (args.contains("parasitics")) {
    words.insert(words.end(), {"-parasitics", args.at("parasitics").get<std::string>()});
  }
  return words;
}

/// A fresh testbench `name`: an existing one of that name is deleted first.
bool new_testbench(support::Runner& run, const std::string& name) {
  if (!sim(run, {"testbench", "list"})) {
    return false;
  }
  for (const std::string& existing : support::value_strings(run.value())) {
    if (existing == name && !sim(run, {"testbench", "delete", name})) {
      return false;
    }
  }
  return sim(run, {"testbench", "new", name});
}

/// `sim <prefix...> <words...>` for each list of words in `lines`.
bool sim_lines(support::Runner& run, const std::vector<std::string>& prefix, const Json& lines) {
  for (const Json& line : lines) {
    std::vector<std::string> words = prefix;
    const std::vector<std::string> rest = strings(line);
    words.insert(words.end(), rest.begin(), rest.end());
    if (!sim(run, std::move(words))) {
      return false;
    }
  }
  return true;
}

/// The PDK, binds, sources, analyses and saved vectors, in that order.
bool testbench_lines(support::Runner& run, const Json& args) {
  if (args.contains("pdk") && !sim(run, {"pdk", args.at("pdk").get<std::string>()})) {
    return false;
  }
  if (!sim_lines(run, {"bind"}, args.value("bind", Json::array())) ||
      !sim_lines(run, {"source"}, args.value("sources", Json::array())) ||
      !sim_lines(run, {"analysis", "add"}, args.at("analysis"))) {
    return false;
  }
  if (!args.contains("save")) {
    return true;
  }
  Json one = Json::array();  // `sim save <vector...>` is one line
  one.push_back(args.at("save"));
  return sim_lines(run, {"save"}, one);
}

/// `sim measure <job> <plot> <kind> <vector> <args...>` per measure.
std::optional<Json> run_measures(support::Runner& run, const std::string& job, const Json& args) {
  Json out = Json::array();
  for (const Json& m : args.value("measures", Json::array())) {
    std::vector<std::string> words{"measure", job, m.at("plot").get<std::string>(), m.at("kind").get<std::string>(),
                                   m.at("vector").get<std::string>()};
    const std::vector<std::string> rest = strings(m.value("args", Json::array()));
    words.insert(words.end(), rest.begin(), rest.end());
    if (!sim(run, std::move(words))) {
      return std::nullopt;
    }
    out.push_back(Json{{"kind", m.at("kind")}, {"vector", m.at("vector")}, {"value", run.text()}});
  }
  return out;
}

}  // namespace

ToolResult simulate(CallContext& ctx, const Json& args) {
  const std::optional<std::vector<std::string>> dut = dut_words(args);
  if (!dut) {
    return support::error(codes::kSchemaMismatch, "simulate needs exactly one DUT: `netlist` (with `subckt`) or "
                                                  "`layout_cell`.");
  }
  const std::string tb = support::string_arg(args, "testbench", "mcp");
  support::Runner run{ctx};
  if (!new_testbench(run, tb) || !sim(run, *dut) || !testbench_lines(run, args)) {
    return run.finish({});
  }
  progress(ctx, 1, kSteps, "testbench");
  if (!sim(run, {"run", "-wait"})) {
    return run.finish({});
  }
  const std::vector<std::string> jobs = support::value_strings(run.value());
  if (jobs.empty()) {
    return support::error(codes::kCommandFailed, "sim run started no job.", run.diagnostics());
  }
  const std::string& job = jobs.front();
  progress(ctx, 2, kSteps, "sim run");
  if (!sim(run, {"status", job})) {
    return run.finish({});
  }
  const std::string status = run.text();
  const std::string csv = tb + ".csv";
  if (!sim(run, {"export", job, csv, "-format", "csv"})) {
    return run.finish({});
  }
  progress(ctx, 3, kSteps, "sim export");
  const std::optional<Json> measures = run_measures(run, job, args);
  if (!measures) {
    return run.finish({});
  }
  progress(ctx, 4, kSteps, "sim measure");
  ToolResult r = run.finish({}, Json{{"job", job}, {"status", status}, {"csv_path", csv}, {"measures", *measures}});
  (void)attach_file_text(ctx, r, csv, catalogue::kMaxInlineNetlist, "CSV");
  return r;
}

}  // namespace hefesto::mcp::run::detail

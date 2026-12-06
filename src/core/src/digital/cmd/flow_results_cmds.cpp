// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `flow results | report | compare | open` (digital-flow-results; tasks.md
// 11.9; Q-DIGITAL-11) and hefesto-cli --flow-results. Browsing only reads
// files: none of these starts a process, and all run on every platform.
//
//   flow results <run dir> [-json]  -> the summary (text, or the JSON of --flow-results --json)
//   flow report <run dir> <report>  -> {{<category> <description> <layer> <points> <multiplicity>} ...}
//                                      <report>: a path relative to the run dir or a report file name
//   flow compare <run dir> <run dir>... [-baseline <n>]
//                                   -> the comparison text
//   flow open <run dir>             -> the top cell of the final layout, read read-only
//
// Owner: RESULTS.

#include <charconv>
#include <ostream>
#include <string>
#include <vector>

#include "digital/cmd/subcommands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/digital/results/cli.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/reports/reports.hpp"
#include "hefesto/digital/results/compare.hpp"
#include "hefesto/digital/results/layout.hpp"
#include "hefesto/digital/results/summary.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::digital::detail {

diag::Outcome<results::RunResults> read_run(platform::FileSystem& files, const std::string& dir);

namespace {

using cmd::CommandContext;
using cmd::CommandResult;
using cmd::Invocation;
using cmd::Value;

}  // namespace

diag::Outcome<results::RunResults> read_run(platform::FileSystem& files, const std::string& dir) {
  const platform::Path run_dir{dir};
  const results::GateSet gates = results::read_design_gates(files, run_dir.parent_path().parent_path());
  auto run = results::read_results(files, run_dir, {}, &gates);
  if (run.ok()) {
    run.value().diagnostics.insert(run.value().diagnostics.end(), gates.warnings.begin(), gates.warnings.end());
  }
  return run;
}

namespace {

void emit_all(CommandContext& ctx, const std::vector<diag::Diagnostic>& diagnostics) {
  for (const diag::Diagnostic& d : diagnostics) {
    if (d.severity != diag::Severity::error) {
      ctx.emit(d);
    } else {
      diag::Diagnostic copy = d;
      copy.severity = diag::Severity::warning;  // a malformed file does not fail browsing
      ctx.emit(copy);
    }
  }
}

CommandResult results_cmd(CommandContext& ctx, const Invocation& inv) {
  const bool json = inv.args.size() == 3 && inv.args[2] == "-json";
  if (inv.args.size() != 2 && !json) {
    return usage("Usage: flow results <run dir> [-json]");
  }
  auto run = read_run(ctx.services().files, inv.args[1]);
  if (!run.ok()) {
    return fail(run.error());
  }
  emit_all(ctx, run.value().diagnostics);
  return CommandResult::success(
      Value{json ? results::results_json(run.value()) : results::results_text(run.value())});
}

std::optional<platform::Path> find_report(const results::RunResults& run, const std::string& name) {
  for (const results::ReportRef& r : run.reports) {
    if (r.path.filename() == name || r.path.lexically_relative(run.run_dir).generic_string() == name) {
      return r.path;
    }
  }
  return std::nullopt;
}

Value points_value(const reports::Violation& v) {
  Value::List points;
  for (const reports::UmPoint& p : v.points) {
    points.emplace_back(Value::List{Value{p.x}, Value{p.y}});
  }
  return Value{std::move(points)};
}

CommandResult report_cmd(CommandContext& ctx, const Invocation& inv) {
  if (inv.args.size() != 3) {
    return usage("Usage: flow report <run dir> <report>");
  }
  auto run = read_run(ctx.services().files, inv.args[1]);
  if (!run.ok()) {
    return fail(run.error());
  }
  const auto path = find_report(run.value(), inv.args[2]);
  const auto kind = path ? reports::report_kind_of(*path) : std::nullopt;
  if (!path || !kind) {
    return fail(diag::make(codes::kMalformedReport, "Run " + run.value().summary.tag + " has no report " + inv.args[2] + "."));
  }
  auto report = reports::read_report_file(ctx.services().files, *path, *kind);
  if (!report.ok()) {
    return fail(report.error());
  }
  emit_all(ctx, report.value().diagnostics);
  Value::List out;
  for (const reports::Violation& v : report.value().violations) {
    const std::string where = v.layer.empty() ? v.net : v.layer;
    out.emplace_back(Value::List{Value{v.category}, Value{v.description}, Value{where}, points_value(v),
                                 Value{static_cast<std::int64_t>(v.multiplicity)}});
  }
  return CommandResult::success(Value{std::move(out)});
}

CommandResult compare_cmd(CommandContext& ctx, const Invocation& inv) {
  std::vector<std::string> dirs;
  std::size_t baseline = 0;
  for (std::size_t i = 1; i < inv.args.size(); ++i) {
    if (inv.args[i] == "-baseline" && i + 1 < inv.args.size()) {
      const std::string& word = inv.args[++i];
      const auto [end, ec] = std::from_chars(word.data(), word.data() + word.size(), baseline);
      if (ec != std::errc{} || end != word.data() + word.size()) {
        return usage("Usage: flow compare <run dir> <run dir>... [-baseline <n>]");
      }
    } else {
      dirs.push_back(inv.args[i]);
    }
  }
  if (dirs.size() < 2 || baseline >= dirs.size()) {
    return usage("Usage: flow compare <run dir> <run dir>... [-baseline <n>]");
  }
  std::vector<results::RunResults> runs;
  for (const std::string& dir : dirs) {
    auto run = read_run(ctx.services().files, dir);
    if (!run.ok()) {
      return fail(run.error());
    }
    runs.push_back(std::move(run).value());
  }
  std::vector<const results::RunResults*> pointers;
  for (const results::RunResults& r : runs) {
    pointers.push_back(&r);
  }
  const results::RunComparison comparison = results::compare_runs(pointers, baseline);
  emit_all(ctx, comparison.diagnostics);
  return CommandResult::success(Value{results::comparison_text(comparison)});
}

CommandResult open_cmd(CommandContext& ctx, const Invocation& inv) {
  if (inv.args.size() != 2) {
    return usage("Usage: flow open <run dir>");
  }
  editor::EditorState* ed = ctx.editor();
  if (ed == nullptr) {
    return fail(diag::make(codes::kMalformedReport, "No layout session to open the final layout in."));
  }
  auto run = read_run(ctx.services().files, inv.args[1]);
  if (!run.ok()) {
    return fail(run.error());
  }
  auto top = results::open_final_layout(*ed, ctx.services().files, run.value());
  if (!top.ok()) {
    return fail(top.error());
  }
  return CommandResult::success(Value{top.value()});
}

}  // namespace

cmd::Handler flow_results_handler(std::string_view name) {
  if (name == "results") {
    return results_cmd;
  }
  if (name == "report") {
    return report_cmd;
  }
  if (name == "compare") {
    return compare_cmd;
  }
  return open_cmd;
}

}  // namespace hefesto::digital::detail

namespace hefesto::digital {

int run_cli_flow_results(const results::CliFlowResultsOptions& options, platform::FileSystem& files, std::ostream& out,
                         diag::DiagnosticSink& sink) {
  auto run = detail::read_run(files, options.run_dir);
  if (!run.ok()) {
    sink.emit(run.error());
    return 1;
  }
  for (diag::Diagnostic d : run.value().diagnostics) {
    d.severity = d.severity == diag::Severity::error ? diag::Severity::warning : d.severity;
    sink.emit(d);
  }
  out << (options.json ? results::results_json(run.value()) : results::results_text(run.value()));
  return 0;
}

}  // namespace hefesto::digital

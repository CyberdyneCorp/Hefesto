// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `irdrop`, `emcheck` and `emrules` (design D3). `irdrop` and `emcheck`
// (round 2) run in the background on the session's task executor with
// progress and cancellation since round 3 (background.hpp); `emrules
// show|validate|export` is implemented (task 3.6).
//
// Owner: IR (`irdrop`), EM (`emcheck`), RULES (`emrules`).

#include "hefesto/reliability/cmd/commands.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/session_log.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/em/run.hpp"
#include "hefesto/reliability/ir/ir.hpp"
#include "hefesto/tech/technology.hpp"
#include "reliability/cmd/background.hpp"
#include "reliability/cmd/options.hpp"
#include "reliability/ir/cosim.hpp"

namespace hefesto::reliability {

namespace {

using cmd::CommandContext;
using cmd::CommandResult;
using cmd::Invocation;

constexpr std::string_view kEmrulesUsage = "emrules [show|validate <file>|export <file>]";

CommandResult usage(std::string_view synopsis) {
  return CommandResult::failure(diag::make_native(codes::kCmdUsage, "usage: " + std::string{synopsis}));
}

diag::Outcome<std::string> read_limited(platform::FileSystem& files, const platform::Path& path,
                                        const Limits& limits) {
  auto size = files.size(path);
  if (size.ok() && size.value() > limits.rule_file_bytes) {
    return diag::make_native(codes::kLimitRuleFile, "EM rule file " + path.generic_string() +
                                                        " is larger than the limit of " +
                                                        std::to_string(limits.rule_file_bytes) + " bytes");
  }
  auto text = files.read_at_most(path, limits.rule_file_bytes + 1);
  if (!text.ok()) {
    return diag::make_native(codes::kCmdFile, "cannot read " + path.generic_string() + ": " + text.error().text);
  }
  return text;
}

const tech::Technology* technology_of(CommandContext& ctx) {
  editor::EditorState* editor = ctx.editor();
  return editor == nullptr || editor->technology == nullptr ? nullptr : editor->technology.get();
}

CommandResult no_technology() {
  return CommandResult::failure(diag::make_native(codes::kCmdFile, "emrules: no technology is loaded"));
}

CommandResult forward(CommandContext& ctx, diag::CollectingSink& sink, CommandResult result) {
  for (const diag::Diagnostic& d : sink.take()) {
    ctx.emit(d);
  }
  return result;
}

CommandResult show(CommandContext& ctx, const tech::Technology& technology) {
  diag::CollectingSink sink;
  auto rules = effective_rules(ctx.services().files, {}, technology.name(), technology, sink);
  if (!rules.ok()) {
    return forward(ctx, sink, CommandResult::failure(rules.error()));
  }
  for (const std::string& line : show_lines(rules.value().set.file())) {
    sink.emit(diag::make_native(codes::kCmdOutput, line));
  }
  return forward(ctx, sink, CommandResult::success());
}

CommandResult validate(CommandContext& ctx, const tech::Technology& technology, const std::string& file) {
  diag::CollectingSink sink;
  auto text = read_limited(ctx.services().files, file, Limits{});
  if (!text.ok()) {
    return CommandResult::failure(text.error());
  }
  auto parsed = parse_rule_file(text.value(), file);
  if (!parsed.ok()) {
    return CommandResult::failure(parsed.error());
  }
  const std::size_t count = parsed.value().rules.size();
  auto resolved = resolve_rules(std::move(parsed).value(), technology, sink);
  if (!resolved.ok()) {
    return forward(ctx, sink, CommandResult::failure(resolved.error()));
  }
  return forward(ctx, sink, CommandResult::success(static_cast<std::int64_t>(count)));
}

CommandResult export_to(CommandContext& ctx, const tech::Technology& technology, const std::string& file) {
  diag::CollectingSink sink;
  auto rules = effective_rules(ctx.services().files, {}, technology.name(), technology, sink);
  if (!rules.ok()) {
    return forward(ctx, sink, CommandResult::failure(rules.error()));
  }
  if (rules.value().text.empty()) {
    return forward(ctx, sink, CommandResult::failure(diag::make_native(codes::kCmdFile, "emrules export: no "
                                                                                        "rule file applies")));
  }
  if (auto st = ctx.services().files.write_atomic(file, rules.value().text); !st.ok()) {
    return CommandResult::failure(diag::make_native(codes::kCmdFile, "cannot write " + file + ": " + st.error().text));
  }
  return forward(ctx, sink, CommandResult::success(file));
}

CommandResult emrules(CommandContext& ctx, const Invocation& inv) {
  const std::vector<std::string>& a = inv.args;
  const std::string sub = a.empty() ? std::string{"show"} : a.front();
  const bool with_file = sub == "validate" || sub == "export";
  if ((sub == "show" && a.size() > 1) || (with_file && a.size() != 2) || (!with_file && sub != "show")) {
    return usage(kEmrulesUsage);
  }
  const tech::Technology* technology = technology_of(ctx);
  if (technology == nullptr) {
    return no_technology();
  }
  if (sub == "show") {
    return show(ctx, *technology);
  }
  return sub == "validate" ? validate(ctx, *technology, a[1]) : export_to(ctx, *technology, a[1]);
}

/// `--fail-on-violation` (hefesto-cli exit codes): 1 with violations, 2 when
/// the run failed; without it the session status is left alone.
void set_exit_status(CommandContext& ctx, bool fail_on_violation, const diag::Outcome<RunSummary>& run) {
  if (fail_on_violation && (!run.ok() || run.value().flagged)) {
    ctx.session().exit_status = run.ok() ? 1 : 2;
  }
}

/// Runs `work` in the background (background.hpp) and answers with the run
/// id, printing `<command>: run <id> stored in <folder>`. The diagnostics
/// the run reported are forwarded once it has ended.
CommandResult run_command(CommandContext& ctx, editor::EditorState& editor, std::string_view command,
                          bool fail_on_violation, const std::function<diag::Outcome<RunSummary>(
                                                      diag::DiagnosticSink&, const ProgressFn&, CancelToken)>& run) {
  diag::CollectingSink sink;
  const RunWork work = [&](const ProgressFn& progress, CancelToken cancel) { return run(sink, progress, cancel); };
  auto summary = run_in_background(editor.reliability, ctx.services().tasks, command, work);
  set_exit_status(ctx, fail_on_violation, summary);
  if (!summary.ok()) {
    return forward(ctx, sink, CommandResult::failure(summary.error()));
  }
  sink.emit(diag::make_native(codes::kCmdOutput, std::string{command} + ": run " + summary.value().id +
                                                     " stored in " + summary.value().folder.generic_string()));
  return forward(ctx, sink, CommandResult::success(summary.value().id));
}

/// `-prepare`: runs the co-simulation job and makes it the run's job.
diag::Status prepare_cosim(CommandContext& ctx, editor::EditorState& editor, IrOptions& options) {
  if (!options.prepare) {
    return diag::Done{};
  }
  if (options.source != LoadSource::cosim) {
    return diag::make_native(codes::kCmdUsage, "irdrop: -prepare needs -source cosim");
  }
  auto job = run_waiting(editor.reliability, "irdrop", [&](const ProgressFn& progress, const WaitFn& waiting) {
    progress("running the co-simulation job");
    return cosim::prepare_job(ctx, editor, options, waiting);
  });
  if (!job.ok()) {
    return job.error();
  }
  ctx.emit(diag::make_native(codes::kCmdOutput, "irdrop: co-simulation job " + job.value() + " completed"));
  options.job = std::move(job).value();
  options.prepare = false;
  return diag::Done{};
}

CommandResult irdrop(CommandContext& ctx, const Invocation& inv) {
  auto parsed = cmdopt::parse_irdrop(inv.args);
  if (!parsed.ok()) {
    return CommandResult::failure(parsed.error());
  }
  editor::EditorState* editor = ctx.editor();
  if (editor == nullptr || editor->technology == nullptr) {
    return CommandResult::failure(diag::make_native(codes::kCmdFile, "irdrop: no technology is loaded"));
  }
  IrOptions options = std::move(parsed.value().options);
  options.app_storage = platform::default_storage_dir();
  if (diag::Status st = prepare_cosim(ctx, *editor, options); !st.ok()) {
    set_exit_status(ctx, parsed.value().fail_on_violation, st.error());
    return CommandResult::failure(st.error());
  }
  platform::FileSystem& files = ctx.services().files;
  return run_command(ctx, *editor, "irdrop", parsed.value().fail_on_violation,
                     [&](diag::DiagnosticSink& sink, const ProgressFn& progress,
                         CancelToken cancel) -> diag::Outcome<RunSummary> {
                       options.progress = progress;
                       auto run = run_irdrop(options, *editor, files, sink, cancel);
                       if (!run.ok()) {
                         return run.error();
                       }
                       return RunSummary{run.value().id, run.value().folder, run.value().violations};
                     });
}

CommandResult emcheck(CommandContext& ctx, const Invocation& inv) {
  auto parsed = cmdopt::parse_emcheck(inv.args);
  if (!parsed.ok()) {
    return CommandResult::failure(parsed.error());
  }
  editor::EditorState* editor = ctx.editor();
  if (editor == nullptr || editor->technology == nullptr) {
    return CommandResult::failure(diag::make_native(codes::kCmdFile, "emcheck: no technology is loaded"));
  }
  EmOptions options = std::move(parsed.value().options);
  options.app_storage = platform::default_storage_dir();
  options.tasks = &ctx.services().tasks;
  platform::FileSystem& files = ctx.services().files;
  return run_command(ctx, *editor, "emcheck", parsed.value().fail_on_violation,
                     [&](diag::DiagnosticSink& sink, const ProgressFn& progress,
                         CancelToken cancel) -> diag::Outcome<RunSummary> {
                       options.progress = progress;
                       auto run = run_emcheck(options, *editor, files, sink, cancel);
                       if (!run.ok()) {
                         return run.error();
                       }
                       return RunSummary{run.value().id, run.value().folder, run.value().failures};
                     });
}

bool add(cmd::CommandRegistry& registry, cmd::CommandSpec spec) {
  return !registry.add(std::move(spec), cmd::kScriptClient).has_value();
}

}  // namespace

diag::Outcome<EffectiveRules> effective_rules(platform::FileSystem& files, const platform::Path& project_folder,
                                              std::string_view pdk, const tech::Technology& technology,
                                              diag::DiagnosticSink& sink, const Limits& limits) {
  RuleSources sources;
  const platform::Path project_file = project_folder / "reliability" / "em-rules.json";
  if (files.exists(project_file)) {
    auto text = read_limited(files, project_file, limits);
    if (!text.ok()) {
      return text.error();
    }
    sources.project = RuleCandidate{RuleOrigin::project, project_file.generic_string(), std::move(text).value(), {}};
  }
  if (const auto bundled = bundled_rule_file(pdk)) {
    sources.pdk_store = RuleCandidate{RuleOrigin::pdk_store, "bundled:" + std::string{pdk} + "/em-rules.json",
                                      std::string{*bundled}, {}};
  }
  auto set = select_rules(sources, pdk, technology, sink, limits);
  if (!set.ok()) {
    return set.error();
  }
  EffectiveRules out;
  const RuleOrigin origin = set.value().origin();
  out.text = origin == RuleOrigin::project ? sources.project->text
             : origin == RuleOrigin::pdk_store ? sources.pdk_store->text
                                               : std::string{};
  out.set = std::move(set).value();
  return out;
}

bool register_reliability_commands(cmd::CommandRegistry& registry) {
  bool ok = add(registry, {"irdrop", std::string{cmdopt::kIrdropUsage},
                           "Runs a static or dynamic IR-drop analysis of supply nets and stores it as a reliability "
                           "run; returns the run id (capability reliability-ir-drop).",
                           irdrop});
  ok = add(registry, {"emcheck", std::string{cmdopt::kEmcheckUsage},
                      "Checks wires and vias against the PDK's electromigration limits and stores the result as a "
                      "reliability run; returns the run id (capability reliability-em-check).",
                      emcheck}) &&
       ok;
  ok = add(registry, {"emrules", std::string{kEmrulesUsage},
                      "Shows the effective electromigration rule file (one line per rule), validates a rule file "
                      "against the technology, or exports the effective file (capability reliability-em-rules).",
                      emrules}) &&
       ok;
  return ok;
}

}  // namespace hefesto::reliability

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `irdrop`, `emcheck` and `emrules` (design D3). `irdrop` and `emcheck`
// answer CORE-NOTIMPL-017 until the IR and EM workstreams land them (round
// 2); `emrules show|validate|export` is implemented (task 3.6).
//
// Owner: IR (`irdrop`), EM (`emcheck`), RULES (`emrules`).

#include "hefesto/reliability/cmd/commands.hpp"

#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/not_implemented.hpp"
#include "hefesto/tech/technology.hpp"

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
  bool ok = add(registry, {"irdrop",
                           "irdrop [-net <name>[=<V>][:power|:ground]]... [-source sim|cosim|estimate|table] "
                           "[-job <job-id>] [-current <net>=<A>]... [-table <file>] [-mode static|dynamic] "
                           "[-window <t1> <t2>] [-step <h>] [-method be|trap] [-budget <net>=<V>]... [-cell <name>]",
                           "Runs a static or dynamic IR-drop analysis of supply nets and stores it as a reliability "
                           "run; returns the run id (capability reliability-ir-drop).",
                           [](CommandContext&, const Invocation&) {
                             return CommandResult::failure(not_implemented("irdrop"));
                           }});
  ok = add(registry, {"emcheck",
                      "emcheck [-net <name>]... [-supplies] [-all] [-source irdrop|cosim|redistribute] "
                      "[-run <irdrop-run-id>] [-job <job-id>] [-window <t1> <t2>] [-temp <C>] [-warn <ratio>] "
                      "[-cell <name>]",
                      "Checks wires and vias against the PDK's electromigration limits and stores the result as a "
                      "reliability run; returns the run id (capability reliability-em-check).",
                      [](CommandContext&, const Invocation&) {
                        return CommandResult::failure(not_implemented("emcheck"));
                      }}) &&
       ok;
  ok = add(registry, {"emrules", std::string{kEmrulesUsage},
                      "Shows the effective electromigration rule file (one line per rule), validates a rule file "
                      "against the technology, or exports the effective file (capability reliability-em-rules).",
                      emrules}) &&
       ok;
  return ok;
}

}  // namespace hefesto::reliability

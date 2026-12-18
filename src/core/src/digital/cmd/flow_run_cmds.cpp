// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The RUN workstream's `flow` subcommands (capability digital-flow-run
// "Flow commands", "Flow installation", "Launch", "Resuming a run",
// "Cancellation", "Run directory management", "Consent and isolation",
// "Platform availability"; Q-DIGITAL-11, -65):
//   flow install add <name> native|nix|container <exe or flake> [-pdk-hashes <path>] [-env NAME=VALUE]...
//   flow install remove <name> | list | check [<name>]
//   flow run <design dir> [-tag <tag>] [-flow <name>] [-from <step>] [-to <step>] [-skip <step>]...
//            [-only <step>] [-j <n>] [-pdk <variant>] [-scl <library>] [-install <name>] [-rerun <tag>]
//   flow resume <run dir> [-from <step>]
//   flow cancel <run dir> | status <run dir> | runs <design dir>
//   flow keep <run dir> [-off] | label <run dir> <label> | delete <run dir> [-yes]
//   flow cleanup <design dir> <days> [-yes]
// A command that starts a process from a script, a key macro, a plugin or
// the agent asks the user each time (the prompt host; nobody to ask or a
// declined question: DIGITAL-RUN-007), besides the consent of
// run/consent.hpp (Q-DIGITAL-65). Results of list, status and runs are Tcl
// lists.
//
// Owner: RUN.

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "digital/cmd/subcommands.hpp"
#include "hefesto/app/settings_layers.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/host_access.hpp"
#include "hefesto/cmd/prompt.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/install/install.hpp"
#include "hefesto/digital/run/runs.hpp"
#include "hefesto/digital/run/session.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::digital::detail {

namespace {

using cmd::CommandContext;
using cmd::CommandResult;
using cmd::Invocation;
using cmd::Value;

std::string format_fraction(double value) {
  std::string text = std::to_string(value);
  while (text.size() > 1 && text.back() == '0') {
    text.pop_back();
  }
  if (!text.empty() && text.back() == '.') {
    text.pop_back();
  }
  return text;
}

Value optional_value(const std::optional<std::size_t>& v) {
  return v ? Value{static_cast<std::int64_t>(*v)} : Value{std::string{}};
}

CommandResult with_notes(CommandResult result, const std::vector<diag::Diagnostic>& notes) {
  result.diagnostics.insert(result.diagnostics.end(), notes.begin(), notes.end());
  return result;
}

/// The yes/no question of a confirmation; false when declined or nobody can be asked.
run::Confirm prompt_confirm(editor::EditorState& editor) {
  return [&editor](std::string_view, const std::string& question) {
    const std::vector<std::string> answers{"no", "yes"};
    const auto answer = editor.prompt == nullptr ? std::nullopt : editor.prompt->try_ask(question, answers, 0);
    return answer && *answer == 1;
  };
}

/// Q-DIGITAL-65: a process start requested by a script, key macro, plugin
/// or the agent needs the user's approval each time.
std::optional<CommandResult> needs_approval(editor::EditorState& editor, const Invocation& inv, std::string_view what) {
  if (cmd::may_reach_host(inv.origin)) {
    return std::nullopt;
  }
  const std::string question = "A " + std::string{cmd::origin_name(inv.origin)} + " asks to " + std::string{what} +
                               ". Allow it?";
  if (prompt_confirm(editor)(codes::kConsent, question)) {
    return std::nullopt;
  }
  return fail(diag::make(codes::kConsent, question + " The user's explicit approval is needed; no process was started."));
}

std::optional<CommandResult> desktop_only(run::FlowRuntime& runtime) {
  if (runtime.platform == HostPlatform::desktop && runtime.host().supported()) {
    return std::nullopt;
  }
  return fail(diag::make(codes::kRunDesktopOnly,
                         "The digital flow is available only in the desktop app on Linux and macOS. No file was "
                         "written."));
}

diag::Outcome<run::LaunchOptions> parse_run_options(const std::vector<std::string>& args, std::size_t first) {
  run::LaunchOptions options;
  for (std::size_t i = first; i < args.size(); i += 2) {
    const bool ok = i + 1 < args.size() && args[i] != "-resume" && run::set_run_option(options, args[i], args[i + 1]);
    if (!ok) {
      return diag::make(diag::codes::kCmdUsage, "flow run: bad option '" + args[i] + "'");
    }
  }
  return options;
}

std::optional<platform::Path> pdk_root_setting(const editor::EditorState& editor) {
  const auto root = editor.settings.effective(app::kPdkRoot);
  return root && !root->value.empty() ? std::optional<platform::Path>{root->value} : std::nullopt;
}

/// prepare_run + launch_run, as `flow run` and `flow resume` share them.
CommandResult start(CommandContext& ctx, editor::EditorState& editor, const platform::Path& design,
                    run::LaunchOptions options) {
  run::FlowRuntime& runtime = run::flow_runtime();
  platform::FileSystem& fs = ctx.services().files;
  const run::PdkInventory pdks = run::read_pdk_inventory(fs, pdk_root_setting(editor));
  auto prepared = run::prepare_run(runtime, run::PrepareInputs{fs, ctx.services().clock, editor.settings, pdks, design,
                                                               std::move(options), prompt_confirm(editor)});
  if (!prepared) {
    return fail(prepared.error());
  }
  auto launched = run::launch_run(runtime, fs, ctx.services().clock, prepared.value());
  if (!launched) {
    return with_notes(fail(launched.error()), prepared.value().notes);
  }
  return with_notes(CommandResult::success(Value{launched.value().tag}), prepared.value().notes);
}

CommandResult run_cmd(CommandContext& ctx, const Invocation& inv) {
  if (inv.args.size() < 2) {
    return usage("Usage: flow run <design dir> [options]");
  }
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return fail(editor.error());
  }
  if (auto refused = desktop_only(run::flow_runtime())) {
    return *refused;
  }
  auto options = parse_run_options(inv.args, 2);
  if (!options) {
    return CommandResult::raised(options.error());
  }
  if (auto refused = needs_approval(*editor.value(), inv, "run the digital flow on " + inv.args[1])) {
    return *refused;
  }
  return start(ctx, *editor.value(), platform::Path{inv.args[1]}, std::move(options).value());
}

CommandResult resume_cmd(CommandContext& ctx, const Invocation& inv) {
  const bool from = inv.args.size() == 4 && inv.args[2] == "-from";
  if (inv.args.size() != 2 && !from) {
    return usage("Usage: flow resume <run dir> [-from <step>]");
  }
  auto editor = cmd::require_editor(ctx);
  auto split = run::split_run_dir(platform::Path{inv.args[1]});
  if (!editor || !split) {
    return fail(!editor ? editor.error() : split.error());
  }
  if (auto refused = desktop_only(run::flow_runtime())) {
    return *refused;
  }
  if (auto refused = needs_approval(*editor.value(), inv, "resume the digital flow run " + inv.args[1])) {
    return *refused;
  }
  run::LaunchOptions options;
  options.resume = true;
  options.tag = split.value().second;
  if (from) {
    options.steps.from = inv.args[3];
  }
  return start(ctx, *editor.value(), split.value().first, std::move(options));
}

CommandResult cancel_cmd(CommandContext& ctx, const Invocation& inv) {
  if (inv.args.size() != 2) {
    return usage("Usage: flow cancel <run dir>");
  }
  auto split = run::split_run_dir(platform::Path{inv.args[1]});
  if (!split) {
    return fail(split.error());
  }
  auto cancelled = run::cancel_run(run::flow_runtime(), ctx.services().files, ctx.services().clock,
                                   split.value().first, split.value().second);
  if (!cancelled) {
    return fail(cancelled.error());
  }
  Value::List sent;
  for (const run::SentSignal& s : cancelled.value().sent) {
    const std::int64_t at_ms = s.at.count();  // milliseconds (no cast: the rep is int64_t or long long)
    sent.emplace_back(Value::List{std::string{run::signal_name(s.signal)}, at_ms});
  }
  return CommandResult::success(Value::List{"status", "cancelled", "signals", sent});
}

CommandResult status_cmd(CommandContext& ctx, const Invocation& inv) {
  if (inv.args.size() != 2) {
    return usage("Usage: flow status <run dir>");
  }
  auto split = run::split_run_dir(platform::Path{inv.args[1]});
  if (!split) {
    return fail(split.error());
  }
  auto report = run::run_status(run::flow_runtime(), ctx.services().files, ctx.services().clock, split.value().first,
                                split.value().second);
  if (!report) {
    return fail(report.error());
  }
  const run::StatusReport& r = report.value();
  const run::RunProgress& p = r.progress;
  return CommandResult::success(Value::List{
      "status", std::string{run::status_name(r.status)},
      "step", p.current_id.empty() ? p.current_slug : p.current_id,
      "ordinal", p.current_ordinal ? Value{static_cast<std::int64_t>(*p.current_ordinal)} : Value{std::string{}},
      "finished", static_cast<std::int64_t>(p.finished),
      "total", optional_value(p.total),
      "fraction", p.fraction ? Value{format_fraction(*p.fraction)} : Value{std::string{}},
      "exit", r.exit_status ? Value{static_cast<std::int64_t>(*r.exit_status)} : Value{std::string{}}});
}

CommandResult runs_cmd(CommandContext& ctx, const Invocation& inv) {
  if (inv.args.size() != 2) {
    return usage("Usage: flow runs <design dir>");
  }
  auto runs = run::list_runs(ctx.services().files, platform::Path{inv.args[1]}, run::flow_runtime().limits);
  if (!runs) {
    return fail(runs.error());
  }
  Value::List out;
  for (const run::RunSummary& s : runs.value()) {
    out.emplace_back(Value::List{"tag", s.tag, "status", s.status, "started", s.started, "ended", s.ended, "version",
                                 s.version, "pdk", s.pdk, "label", s.label, "kept", s.kept ? 1 : 0});
  }
  return CommandResult::success(Value{std::move(out)});
}

/// keep, label: one edit of .hefesto/digital.json; nothing in the run directory changes.
CommandResult edit_data(CommandContext& ctx, const std::string& run_dir,
                        const std::function<void(run::DesignData&, const std::string&)>& edit) {
  if (auto refused = desktop_only(run::flow_runtime()); refused && run::flow_runtime().platform != HostPlatform::desktop) {
    return *refused;
  }
  auto split = run::split_run_dir(platform::Path{run_dir});
  if (!split) {
    return fail(split.error());
  }
  platform::FileSystem& fs = ctx.services().files;
  if (!fs.exists(run::run_dir(split.value().first, split.value().second))) {
    return fail(diag::make(diag::codes::kCmdUsage, "No run directory " + run_dir + "."));
  }
  run::DesignData data = run::DesignData::load(fs, split.value().first, run::flow_runtime().limits);
  edit(data, split.value().second);
  if (auto saved = data.save(fs, split.value().first); !saved) {
    return fail(saved.error());
  }
  return with_notes(CommandResult::success(), data.notes);
}

CommandResult keep_cmd(CommandContext& ctx, const Invocation& inv) {
  const bool off = inv.args.size() == 3 && inv.args[2] == "-off";
  if (inv.args.size() != 2 && !off) {
    return usage("Usage: flow keep <run dir> [-off]");
  }
  return edit_data(ctx, inv.args[1], [off](run::DesignData& d, const std::string& tag) { d.set_kept(tag, !off); });
}

CommandResult label_cmd(CommandContext& ctx, const Invocation& inv) {
  if (inv.args.size() != 3) {
    return usage("Usage: flow label <run dir> <label>");
  }
  const std::string label = inv.args[2];
  return edit_data(ctx, inv.args[1], [&label](run::DesignData& d, const std::string& tag) { d.set_label(tag, label); });
}

/// `-yes`, or the prompt host's yes (no prompt host: not confirmed).
bool confirmed(CommandContext& ctx, bool yes, const std::string& question) {
  auto editor = cmd::require_editor(ctx);
  return yes || (editor && prompt_confirm(*editor.value())(codes::kRunActive, question));
}

CommandResult delete_cmd(CommandContext& ctx, const Invocation& inv) {
  const bool yes = inv.args.size() == 3 && inv.args[2] == "-yes";
  if (inv.args.size() != 2 && !yes) {
    return usage("Usage: flow delete <run dir> [-yes]");
  }
  if (run::flow_runtime().platform != HostPlatform::desktop) {
    return *desktop_only(run::flow_runtime());
  }
  auto split = run::split_run_dir(platform::Path{inv.args[1]});
  if (!split) {
    return fail(split.error());
  }
  run::FlowRuntime& runtime = run::flow_runtime();
  platform::FileSystem& fs = ctx.services().files;
  const auto& [design, tag] = split.value();
  if (run::active_tag(runtime, fs, design) == tag) {
    return fail(diag::make(codes::kRunActive, "Run " + tag + " is active; cancel it before deleting it."));
  }
  const auto bytes = run::run_disk_usage(fs, run::run_dir(design, tag), runtime.limits);
  const std::string question = "Delete the run directory " + run::run_dir(design, tag).string() + " (" +
                               std::to_string(bytes ? bytes.value() : 0) + " bytes)?";
  if (!confirmed(ctx, yes, question)) {
    return fail(diag::make(diag::codes::kCmdUsage, question + " Not confirmed (give -yes): nothing was deleted."));
  }
  if (auto done = run::delete_run(fs, design, tag, runtime.limits); !done) {
    return fail(done.error());
  }
  return CommandResult::success();
}

/// The age word of `flow cleanup`: a whole non-negative number, else -1.
int cleanup_days(const std::string& word) {
  int days = -1;
  const auto [end, ec] = std::from_chars(word.data(), word.data() + word.size(), days);
  return ec == std::errc{} && end == word.data() + word.size() ? days : -1;
}

CommandResult cleanup_cmd(CommandContext& ctx, const Invocation& inv) {
  const bool yes = inv.args.size() == 4 && inv.args[3] == "-yes";
  const int days = inv.args.size() >= 3 ? cleanup_days(inv.args[2]) : -1;
  if ((inv.args.size() != 3 && !yes) || days < 0) {
    return usage("Usage: flow cleanup <design dir> <days> [-yes]");
  }
  if (days > run::kMaxCleanupDays) {
    return fail(diag::make(codes::kRunLimit, "flow cleanup takes at most " + std::to_string(run::kMaxCleanupDays) +
                                                 " days; nothing was deleted."));
  }
  run::FlowRuntime& runtime = run::flow_runtime();
  platform::FileSystem& fs = ctx.services().files;
  const platform::Path design{inv.args[1]};
  auto runs = run::list_runs(fs, design, runtime.limits);
  if (!runs) {
    return fail(runs.error());
  }
  const auto active = run::active_tag(runtime, fs, design);
  std::vector<std::string> tags =
      run::cleanup_candidates(runs.value(), days, std::filesystem::file_time_type::clock::now());
  std::erase_if(tags, [&](const std::string& t) { return active && *active == t; });
  Value::List proposed(tags.begin(), tags.end());
  std::string question = "Delete " + std::to_string(tags.size()) + " runs older than " + inv.args[2] + " days?";
  if (tags.empty() || !confirmed(ctx, yes, question)) {
    return CommandResult::success(Value::List{"deleted", Value::List{}, "proposed", proposed});
  }
  for (const std::string& tag : tags) {
    if (auto done = run::delete_run(fs, design, tag, runtime.limits); !done) {
      return fail(done.error());
    }
  }
  return CommandResult::success(Value::List{"deleted", proposed, "proposed", Value::List{}});
}

// ---- flow install ----

diag::Outcome<install::Installation> parse_installation(const std::vector<std::string>& args) {
  const auto mode = args.size() >= 5 ? install::parse_mode(args[3]) : std::nullopt;
  if (!mode) {
    return diag::make(diag::codes::kCmdUsage,
                      "Usage: flow install add <name> native|nix|container <executable or flake> [-pdk-hashes <path>] "
                      "[-env NAME=VALUE]...");
  }
  install::Installation inst{args[2], *mode, args[4], {}, {}, {}};
  for (std::size_t i = 5; i < args.size(); i += 2) {
    const std::string value = i + 1 < args.size() ? args[i + 1] : std::string{};
    const std::size_t equals = value.find('=');
    if (i + 1 < args.size() && args[i] == "-pdk-hashes") {
      inst.pdk_hashes = value;
    } else if (i + 1 < args.size() && args[i] == "-env" && equals != std::string::npos && equals > 0) {
      inst.overrides.emplace_back(value.substr(0, equals), value.substr(equals + 1));
    } else {
      return diag::make(diag::codes::kCmdUsage, "flow install add: bad option '" + args[i] + "'");
    }
  }
  if (!run::valid_tag(inst.name)) {
    return diag::make(diag::codes::kCmdUsage, "flow install add: '" + inst.name + "' is not a valid name.");
  }
  return inst;
}

/// Queries the version (Flow installation); a warning when untested.
diag::Outcome<std::string> query(CommandContext& ctx, install::Installation& inst, std::vector<diag::Diagnostic>& notes) {
  run::FlowRuntime& runtime = run::flow_runtime();
  const run::Environment env = runtime.login_environment(ctx.services().files, notes);
  auto version = install::query_version(runtime.host(), ctx.services().files, runtime.pacer(), inst, env,
                                        runtime.scratch_path(), runtime.limits);
  if (!version) {
    return version.error();
  }
  inst.version = version.value();
  if (!install::is_tested(inst.version)) {
    notes.push_back(diag::make(codes::kUntestedVersion, "LibreLane " + inst.version + " of installation '" + inst.name +
                                                            "' is not in Hefesto's tested set (3.0.17); the first run "
                                                            "with it asks for confirmation."));
  }
  return version;
}

CommandResult store(CommandContext& ctx, editor::EditorState& editor, const std::vector<install::Installation>& all,
                    Value value, const std::vector<diag::Diagnostic>& notes) {
  install::write_installations(editor.settings, all);
  if (auto saved = install::persist_user_settings(ctx.services().files, run::flow_runtime().preferences_path(),
                                                  editor.settings);
      !saved) {
    return with_notes(fail(saved.error()), notes);
  }
  return with_notes(CommandResult::success(std::move(value)), notes);
}

CommandResult install_add(CommandContext& ctx, editor::EditorState& editor, const Invocation& inv,
                          std::vector<install::Installation> all) {
  auto inst = parse_installation(inv.args);
  if (!inst) {
    return CommandResult::raised(inst.error());
  }
  if (auto refused = needs_approval(editor, inv, "run " + inst.value().target + " --bare-version")) {
    return *refused;
  }
  std::vector<diag::Diagnostic> notes;
  auto version = query(ctx, inst.value(), notes);
  if (!version) {
    return with_notes(fail(version.error()), notes);
  }
  std::erase_if(all, [&](const install::Installation& i) { return i.name == inst.value().name; });
  if (all.size() >= run::flow_runtime().limits.installations) {
    return fail(diag::make(codes::kRunLimit, "The limit of registered installations was reached."));
  }
  all.push_back(inst.value());
  return store(ctx, editor, all, Value{version.value()}, notes);
}

CommandResult install_check(CommandContext& ctx, editor::EditorState& editor, const Invocation& inv,
                            std::vector<install::Installation> all) {
  if (auto refused = needs_approval(editor, inv, "query the LibreLane installations' versions")) {
    return *refused;
  }
  std::vector<diag::Diagnostic> notes;
  Value::List out;
  for (install::Installation& inst : all) {
    if (inv.args.size() == 3 && inst.name != inv.args[2]) {
      continue;
    }
    auto version = query(ctx, inst, notes);
    if (!version) {
      return with_notes(fail(version.error()), notes);
    }
    out.emplace_back(Value::List{inst.name, inst.version});
  }
  if (inv.args.size() == 3 && out.empty()) {
    return fail(diag::make(codes::kInstallUnusable, "No LibreLane installation is named '" + inv.args[2] + "'."));
  }
  return store(ctx, editor, all, Value{std::move(out)}, notes);
}

Value::List installation_list(const std::vector<install::Installation>& all) {
  Value::List out;
  for (const install::Installation& i : all) {
    out.emplace_back(Value::List{"name", i.name, "mode", std::string{install::mode_name(i.mode)}, "target", i.target,
                                 "version", i.version, "tested", install::is_tested(i.version) ? 1 : 0});
  }
  return out;
}

CommandResult flow_install(CommandContext& ctx, const Invocation& inv) {
  const std::string action = inv.args.size() >= 2 ? inv.args[1] : std::string{};
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return fail(editor.error());
  }
  auto all = install::read_installations(editor.value()->settings, run::flow_runtime().limits);
  if (!all) {
    return fail(all.error());
  }
  if (action == "list" && inv.args.size() == 2) {
    return CommandResult::success(Value{installation_list(all.value())});
  }
  if (action == "remove" && inv.args.size() == 3) {
    auto rest = all.value();
    std::erase_if(rest, [&](const install::Installation& i) { return i.name == inv.args[2]; });
    return store(ctx, *editor.value(), rest, Value{}, {});
  }
  const bool runs_process = action == "add" || (action == "check" && inv.args.size() <= 3);
  if (!runs_process) {
    return usage("Usage: flow install add|remove|list|check ...");
  }
  if (auto refused = desktop_only(run::flow_runtime())) {
    return *refused;
  }
  return action == "add" ? install_add(ctx, *editor.value(), inv, std::move(all).value())
                         : install_check(ctx, *editor.value(), inv, std::move(all).value());
}

}  // namespace

cmd::Handler flow_run_handler(std::string_view name) {
  static const std::vector<std::pair<std::string_view, cmd::Handler>> kHandlers{
      {"install", flow_install}, {"run", run_cmd},     {"resume", resume_cmd}, {"cancel", cancel_cmd},
      {"status", status_cmd},    {"runs", runs_cmd},   {"keep", keep_cmd},     {"label", label_cmd},
      {"delete", delete_cmd},    {"cleanup", cleanup_cmd}};
  for (const auto& [n, handler] : kHandlers) {
    if (n == name) {
      return handler;
    }
  }
  const std::string usage_text = "Usage: flow " + std::string{name};  // not a run subcommand (none is unregistered)
  return [usage_text](cmd::CommandContext&, const cmd::Invocation&) { return usage(usage_text); };
}

}  // namespace hefesto::digital::detail

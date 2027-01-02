// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `signoff` command (see hefesto/tapeout/signoff/cmd/command.hpp;
// Q-TAPEOUT-56, -62, -67, -146).
//
// Owner: CMD.

#include "hefesto/tapeout/signoff/cmd/command.hpp"

#include <charconv>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/reliability/signoff/signoff.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/signoff/cmd/support.hpp"
#include "hefesto/tapeout/signoff/klayout/evaluator.hpp"
#include "hefesto/tapeout/signoff/profile/program.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "tapeout/signoff/cmd/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

using cmd::CommandResult;
using cmd::Value;

constexpr std::string_view kUsage =
    "signoff run|status|list|report|waive|unwaive|attach|delete|profiles|panel [args]";

platform::Path base_of(const SignoffArguments& args) { return platform::Path{args.out.value_or("signoff")}; }

Value list_of(const std::vector<std::string>& words) {
  Value::List list;
  for (const auto& w : words) {
    list.emplace_back(w);
  }
  return Value{std::move(list)};
}

std::string_view state_word(const RunResult& run, const Readiness& readiness) {
  if (run.state != RunState::complete) {
    return "incomplete";
  }
  return readiness.ready ? "ready" : "not-ready";
}

WaiverEvaluation evaluation_of(platform::FileSystem& files, const platform::Path& base, const StoredRun& stored) {
  auto store = load_waivers(files, base);
  if (!store.ok()) {
    return {};
  }
  auto evaluated = evaluate(store.value(), stored.run, stored.profile);
  return evaluated.ok() ? evaluated.value() : WaiverEvaluation{};
}

CommandResult run_sub(cmd::CommandContext& ctx, const SignoffArguments& args) {
  RunControls controls;
  if (editor::EditorState* editor = ctx.editor(); editor != nullptr) {
    controls.written = editor->written_layouts;
    controls.providers = [editor](ProviderRegistry& providers) {
      reliability::register_signoff_item(providers, *editor);  // em-ir (m10-reliability 11.1)
    };
  }
  auto outcome = run_with_arguments(args, ctx.services(), ctx.project().compat.magic_compat, controls);
  if (!outcome.ok()) {
    return CommandResult::failure(outcome.error());
  }
  const RunOutcome& o = outcome.value();
  for (const diag::Diagnostic& w : o.warnings) {
    ctx.emit(w);
  }
  return CommandResult::success(
      Value{Value::List{Value{o.run.run_id}, Value{std::string{state_word(o.run, o.readiness)}}, list_of(o.readiness.blocking)}});
}

CommandResult status_sub(cmd::CommandContext& ctx, const SignoffArguments& args) {
  const std::optional<std::string> id =
      args.positional.empty() ? std::nullopt : std::optional<std::string>{args.positional.front()};
  auto stored = load_run(ctx.services().files, base_of(args), id);
  if (!stored.ok()) {
    return CommandResult::failure(stored.error());
  }
  const Readiness r = evaluate_ready(stored.value().run, stored.value().profile,
                                     evaluation_of(ctx.services().files, base_of(args), stored.value()));
  return CommandResult::success(Value{Value::List{Value{std::string{r.ready ? "ready" : "not-ready"}}, list_of(r.blocking)}});
}

CommandResult list_sub(cmd::CommandContext& ctx, const SignoffArguments& args) {
  return CommandResult::success(list_of(list_runs(ctx.services().files, base_of(args))));
}

CommandResult report_sub(cmd::CommandContext& ctx, const SignoffArguments& args) {
  auto stored = load_run(ctx.services().files, base_of(args), args.positional.front());
  if (!stored.ok()) {
    return CommandResult::failure(stored.error());
  }
  const platform::Path& f = stored.value().folder;
  return CommandResult::success(list_of({(f / "results.json").generic_string(), (f / "results.md").generic_string(),
                                         (f / "results.xml").generic_string()}));
}

CommandResult delete_sub(cmd::CommandContext& ctx, const SignoffArguments& args) {
  if (auto s = delete_run(ctx.services().files, base_of(args), args.positional.front()); !s.ok()) {
    return CommandResult::failure(s.error());
  }
  return CommandResult::success();
}

// The generic profiles, then the built-in program profiles (Q-TAPEOUT-320).
CommandResult profiles_sub() {
  std::vector<std::string> ids = generic_profile_ids();
  const std::vector<std::string> programs = builtin_program_profile_ids();
  ids.insert(ids.end(), programs.begin(), programs.end());
  return CommandResult::success(list_of(ids));
}

std::optional<std::size_t> marker_index(const std::optional<std::string>& text) {
  if (!text) {
    return std::nullopt;
  }
  std::size_t n = 0;
  const auto [end, ec] = std::from_chars(text->data(), text->data() + text->size(), n);
  if (ec != std::errc{} || end != text->data() + text->size() || n == 0) {
    return std::size_t{0};  // invalid: rejected by the caller
  }
  return n;
}

diag::Outcome<Waiver> waiver_for(const StoredRun& stored, const SignoffArguments& args, std::string created) {
  const std::string& item_id = args.positional.front();
  if (auto refused = refuse_waiver(stored.profile, stored.run, item_id)) {
    return *refused;
  }
  const auto& items = stored.run.items;
  const auto item = std::find_if(items.begin(), items.end(), [&](const ItemResult& r) { return r.id == item_id; });
  Waiver w;
  w.item = item_id;
  w.rule = args.rule;
  w.reason = *args.reason;
  w.created = std::move(created);
  const auto index = marker_index(args.marker);
  if (index) {
    if (*index == 0 || *index > item->markers.size()) {
      return diag::make(cmd_codes::kUsage, "signoff waive: -marker must be 1 to " + std::to_string(item->markers.size()));
    }
    w.geometry = item->markers[*index - 1].geometry;
    w.rule = args.rule ? args.rule : std::optional<std::string>{item->markers[*index - 1].rule};
  } else {
    w.messages_sha256 = messages_sha256(item->messages);
  }
  return w;
}

CommandResult save_and_rewrite(cmd::CommandContext& ctx, const SignoffArguments& args, const WaiverStore& store,
                               const std::optional<StoredRun>& stored, Value value) {
  auto& files = ctx.services().files;
  if (auto s = store.save(files, base_of(args) / "waivers.json"); !s.ok()) {
    return CommandResult::failure(s.error());
  }
  if (stored) {
    auto evaluated = evaluate(store, stored->run, stored->profile);
    if (evaluated.ok()) {
      if (auto written = rewrite_reports(files, stored->folder, stored->run, stored->profile, evaluated.value());
          !written.ok()) {
        ctx.emit(rewrite_warning("the reports", written.error()));
      }
    }
  }
  return CommandResult::success(std::move(value));
}

CommandResult waive_sub(cmd::CommandContext& ctx, const SignoffArguments& args) {
  auto& files = ctx.services().files;
  auto stored = load_run(files, base_of(args), args.run);
  auto store = stored.ok() ? load_waivers(files, base_of(args)) : diag::Outcome<WaiverStore>{stored.error()};
  if (!store.ok()) {
    return CommandResult::failure(store.error());
  }
  auto waiver = waiver_for(stored.value(), args, platform::format_utc_timestamp(ctx.services().clock.wall_now()));
  if (!waiver.ok()) {
    return CommandResult::failure(waiver.error());
  }
  const std::string id = waiver_id(waiver.value());
  if (auto s = store.value().add(std::move(waiver).value()); !s.ok()) {
    return CommandResult::failure(s.error());
  }
  return save_and_rewrite(ctx, args, store.value(), stored.value(), Value{id});
}

CommandResult unwaive_sub(cmd::CommandContext& ctx, const SignoffArguments& args) {
  auto& files = ctx.services().files;
  auto store = load_waivers(files, base_of(args));
  if (!store.ok()) {
    return CommandResult::failure(store.error());
  }
  if (auto s = store.value().remove(args.positional.front()); !s.ok()) {
    return CommandResult::failure(s.error());
  }
  auto stored = load_run(files, base_of(args), args.run);
  return save_and_rewrite(ctx, args, store.value(), stored.ok() ? std::optional<StoredRun>{stored.value()} : std::nullopt,
                          Value{});
}

CommandResult attach_sub(cmd::CommandContext& ctx, const SignoffArguments& args) {
  auto& files = ctx.services().files;
  auto stored = load_run(files, base_of(args), args.run);
  if (!stored.ok()) {
    return CommandResult::failure(stored.error());
  }
  StoredRun& s = stored.value();
  auto decision = attach_report(files, s.run, s.profile, args.positional[0], platform::Path{args.positional[1]});
  if (!decision.ok()) {
    return CommandResult::failure(decision.error());
  }
  if (auto w = rewrite_reports(files, s.folder, s.run, s.profile, evaluation_of(files, base_of(args), s)); !w.ok()) {
    return CommandResult::failure(w.error());
  }
  return CommandResult::success(Value{std::string{to_string(decision.value().match)}});
}

// `signoff panel` (Q-TAPEOUT-324): the host's Sign-off panel, so that
// Window > Sign-off and the DRC panel's Sign-off row open it through the
// console like every other panel action.
CommandResult panel_sub() {
  const SignoffHost& host = signoff_host();
  if (!host.open_panel) {
    return CommandResult::failure(diag::make(diag::codes::kPlatformUnsupported, "signoff panel: this host has no Sign-off panel"));
  }
  host.open_panel();
  return CommandResult::success();
}

CommandResult dispatch(cmd::CommandContext& ctx, const SignoffArguments& args) {
  const std::string& sub = args.subcommand;
  if (sub == "run") return run_sub(ctx, args);
  if (sub == "status") return status_sub(ctx, args);
  if (sub == "list") return list_sub(ctx, args);
  if (sub == "report") return report_sub(ctx, args);
  if (sub == "waive") return waive_sub(ctx, args);
  if (sub == "unwaive") return unwaive_sub(ctx, args);
  if (sub == "attach") return attach_sub(ctx, args);
  if (sub == "delete") return delete_sub(ctx, args);
  if (sub == "panel") return panel_sub();
  return profiles_sub();
}

CommandResult run_signoff_command(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  auto args = parse_signoff_arguments(inv.args);
  if (!args.ok()) {
    return CommandResult::failure(args.error());
  }
  return dispatch(ctx, args.value());
}

}  // namespace

bool register_signoff_command(cmd::CommandRegistry& registry) {
  cmd::CommandSpec spec{
      "signoff", std::string{kUsage},
      "Runs the tapeout sign-off checklist on a GDS or OASIS file and manages its runs, waivers and attached "
      "reports (capability tapeout-signoff-checklist).",
      run_signoff_command};
  return !registry.add(std::move(spec)).has_value();
}

}  // namespace hefesto::tapeout::signoff

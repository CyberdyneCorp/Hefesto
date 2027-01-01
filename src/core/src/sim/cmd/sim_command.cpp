// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `sim` command's entry point and its Call (simulation-command
// "Command and option matching", "Return values and errors in scripts",
// "Headless and batch use", "Testbench persistence").
//
// Owner: SIMCMD.

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include "hefesto/cell/timestamps.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/extract/command/run.hpp"
#include "hefesto/gds/write/subtree.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/schem/cmd/session_environment.hpp"
#include "hefesto/script/interp.hpp"
#include "hefesto/sim/cmd/codes.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/engine/engine.hpp"
#include "hefesto/sim/engine/pool.hpp"
#include "hefesto/tech/technology.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim {

const TestbenchExtras& extras_of(const Testbench& tb) {
  static const TestbenchExtras kDefaults;
  return tb.extras ? *tb.extras : kDefaults;
}

namespace cmdimpl {

namespace {

[[nodiscard]] bool is_final(JobState state) {
  return state == JobState::completed || state == JobState::failed || state == JobState::cancelled;
}

std::size_t current_index(const std::vector<Testbench>& tbs) {
  for (std::size_t i = 0; i < tbs.size(); ++i) {
    if (extras_of(tbs[i]).current) {
      return i;
    }
  }
  return tbs.size();
}

}  // namespace

Call::Call(cmd::CommandContext& context, editor::EditorState& state, std::string_view name, Args words)
    : ctx(context), editor(state), session(state.sim), option(name), args(std::move(words)) {}

Result Call::usage() const {
  return fail(cmd_codes::kUsage, "Usage: sim " + std::string{option_syntax(option)});
}

Result Call::fail(std::string_view code, std::string text) {
  return Result::raised(diag::make(code, std::move(text)));
}

Result Call::fail(diag::Diagnostic error) {
  return Result::raised(std::move(error));
}

std::optional<std::size_t> Call::keyword(std::string_view word, const std::vector<std::string_view>& names) {
  if (word.find("::") != std::string_view::npos) {
    return std::nullopt;
  }
  const auto match = cmd::match_name(word, names);
  if (match.status != cmd::LookupStatus::found) {
    return std::nullopt;
  }
  return match.index;
}

bool Call::headless() const {
  return !editor.display_running;
}

const Testbench* Call::current() const {
  const std::size_t i = current_index(session.testbenches);
  return i < session.testbenches.size() ? &session.testbenches[i] : nullptr;
}

diag::Outcome<const Testbench*> Call::require_testbench() const {
  if (const Testbench* tb = current()) {
    return tb;
  }
  return diag::make(cmd_codes::kTestbench, "sim: no testbench; use \"sim testbench new <name>\"");
}

Result Call::edit(const std::function<diag::Status(Testbench&, TestbenchExtras&)>& change) {
  const std::size_t i = current_index(session.testbenches);
  if (i >= session.testbenches.size()) {
    return fail(require_testbench().error());
  }
  std::vector<Testbench> next = session.testbenches;
  TestbenchExtras extras = extras_of(next[i]);
  if (auto status = change(next[i], extras); !status.ok()) {
    return fail(status.error());
  }
  next[i].extras = std::make_shared<const TestbenchExtras>(std::move(extras));
  const std::string name = next[i].name;  // before `next` is moved
  return replace_all(std::move(next), {name});
}

Result Call::replace_all(std::vector<Testbench> next, const std::vector<std::string>& saved,
                         const std::string& removed) {
  platform::FileSystem& files = ctx.services().files;
  for (const Testbench& tb : next) {
    if (std::find(saved.begin(), saved.end(), tb.name) == saved.end()) {
      continue;
    }
    if (auto status = save_testbench(files, tb); !status.ok()) {
      return fail(cmd_codes::kSave, "sim: cannot save simulations/" + tb.name + "/testbench.json: " +
                                        status.error().text);
    }
  }
  if (!removed.empty()) {
    (void)files.remove("simulations/" + removed + "/testbench.json");
  }
  record_testbench_undo(editor, files, session.testbenches, next);
  session.testbenches = std::move(next);
  return Result::success();
}

JobManager& Call::jobs() {
  return job_manager(ctx, session);  // M9 R7: shared with `schematic simulate`
}

ResultStore& Call::results() {
  return result_store(ctx, session);
}

namespace {

/// The base request of a layout DUT's extraction, as the `extract` command
/// builds it (fix pass, review of PR #155): the command's subtree loader,
/// the session clock and the project's Tcl globals for `$NAME` substrate
/// names.
extract::RunRequest extraction_request(cmd::CommandContext& ctx, editor::EditorState& editor) {
  extract::RunRequest r;
  r.loader = gds::command_subtree_loader(ctx, editor);
  r.now = cell::stamp_from_time(ctx.services().clock.wall_now());
  editor::EditorState* state = &editor;
  r.variable = [state](std::string_view name) -> std::optional<std::string> {
    if (state->script.interp == nullptr) {
      return std::nullopt;
    }
    const std::optional<cmd::Value> v = state->script.interp->get_var(name);
    return v ? std::optional<std::string>{v->to_string()} : std::nullopt;
  };
  return r;
}

/// The project folder: the folder hefesto-cli and the desktop shell run a
/// project in, which relative project paths resolve against (as the
/// `schematic` commands make their file names absolute).
std::string project_folder() {
  std::error_code ec;
  const std::filesystem::path folder = std::filesystem::current_path(ec);
  return ec ? std::string{} : folder.generic_string();
}

}  // namespace

diag::Outcome<PreparedDeck> Call::prepare_deck(const Testbench& tb, const DutPostProcessor& dut) const {
  DeckContext context;
  context.dut_post_processor = dut;
  context.files = &ctx.services().files;
  // M9 R7: "Model library resolution" rule 6, and a relative `sim dut
  // schematic <file>` resolves against the project folder, so its document
  // and symbol folders are absolute as the schematic netlister needs.
  context.project_dir = project_folder();
  if (tb.dut.kind == CircuitSource::Kind::schematic) {
    context.base_dir = context.project_dir;
  }
  context.editor = &editor;
  context.magic_compat = ctx.project().compat.magic_compat;  // a layout DUT follows the session's mode
  context.extraction = std::make_shared<const extract::RunRequest>(extraction_request(ctx, editor));
  context.schematic_environment = schem::session_environment(ctx, editor.schem);
  std::vector<std::string> roots;
  for (const auto& root : ctx.services().pdks.roots()) {
    roots.push_back(root.string());
  }
  auto deck_tb = compose_testbench(tb, ctx.services().files);
  if (!deck_tb.ok()) {
    return deck_tb.error();
  }
  if (tb.pdk.empty() || !tb.model_lines.empty()) {
    return prepare(deck_tb.value(), context);
  }
  deck_tb.value().model_lines = descriptor_model_lines(ctx.services().files, tb.pdk, tb.corner, roots, context.pdk_store);
  auto deck = prepare(deck_tb.value(), context);
  // M9 R14 (R14-SIM-3): an optional variable's library when the prepared deck uses its devices; the deck is
  // prepared again with that line after the always-used ones.
  const auto optional = descriptor_optional_lines(ctx.services().files, tb.pdk, tb.corner, context.pdk_store);
  const std::vector<std::string> used = deck.ok() ? used_model_lines(optional, deck.value().lines)
                                                  : std::vector<std::string>{};
  if (used.empty()) {
    return deck;
  }
  std::vector<std::string>& lines = deck_tb.value().model_lines;
  lines.insert(lines.end(), used.begin(), used.end());
  return prepare(deck_tb.value(), context);
}

void Call::remember_job(const JobId& id) {
  if (std::find(session.stored_jobs.begin(), session.stored_jobs.end(), id) == session.stored_jobs.end()) {
    session.stored_jobs.push_back(id);
  }
}

void Call::wait_for(const std::vector<JobId>& ids) {
  JobManager& manager = jobs();
  const auto pending = [&] {
    return std::any_of(ids.begin(), ids.end(), [&](const JobId& id) {
      const auto state = manager.state(id);
      return state && !is_final(*state);
    });
  };
  while (pending()) {
    manager.poll_for(std::chrono::milliseconds(5));
  }
}

namespace {

Result help_cmd(Call& /*call*/) {
  std::vector<std::string> lines;
  for (const std::string_view name : sim_option_names()) {
    lines.push_back(std::string{option_syntax(name)});
  }
  return Result::success(list_value(lines));
}

struct Route {
  std::string_view option;
  Handler handler;
};

constexpr std::array<Route, 38> kRoutes{{
    {"testbench", testbench_cmd}, {"dut", dut_cmd},           {"bind", bind_cmd},
    {"source", source_cmd},       {"extra", extra_cmd},       {"pdk", pdk_cmd},
    {"corner", corner_cmd},       {"corners", corners_cmd},   {"analysis", analysis_cmd},
    {"save", save_cmd},           {"option", option_cmd},     {"deck", deck_cmd},
    {"run", run_cmd},             {"sweep", sweep_cmd},       {"doe", doe_cmd},
    {"runset", runset_cmd},       {"mc", mc_cmd},             {"status", status_cmd},
    {"pause", job_control_cmd},   {"resume", job_control_cmd}, {"cancel", job_control_cmd},
    {"jobs", jobs_cmd},           {"plots", plots_cmd},       {"vectors", vectors_cmd},
    {"vector", vector_cmd},       {"measure", measure_cmd},   {"meas", meas_cmd},
    {"spec", spec_cmd},           {"stats", stats_cmd},   {"opt", delegated_cmd},
    {"export", export_cmd},       {"import", import_cmd},     {"probe", viewer_cmd},
    {"view", viewer_cmd},         {"cursor", viewer_cmd},     {"annotate", viewer_cmd},
    {"engine", engine_cmd},       {"help", help_cmd},
}};

Result run_sim(cmd::CommandContext& ctx, const cmd::Invocation& invocation) {
  auto editor = cmd::require_editor(ctx);
  if (!editor.ok()) {
    return Result::raised(editor.error());
  }
  if (invocation.args.empty()) {
    Call call{ctx, *editor.value(), "help", {}};
    return help_cmd(call);
  }
  auto option = match_sim_option(invocation.args.front());
  if (!option.ok()) {
    return Result::raised(option.error());
  }
  Call call{ctx, *editor.value(), option.value(),
            Args(invocation.args.begin() + 1, invocation.args.end())};
  // Engine events wait for a poll: every `sim` call applies them first.
  if (editor.value()->sim.engine != EngineStatus::unknown) {
    editor.value()->sim.jobs.poll();
    store_finished_jobs(ctx, editor.value()->sim);  // M9 R7 fix pass: jobs that ended since
  }
  for (const Route& route : kRoutes) {
    if (route.option == option.value()) {
      return route.handler(call);
    }
  }
  return call.usage();
}

}  // namespace

}  // namespace cmdimpl

bool register_sim_command(cmd::CommandRegistry& registry) {
  cmd::CommandSpec spec{"sim", "sim <option> [args...]",
                        "Simulation: testbenches, jobs, results, run sets and the engine (capability "
                        "simulation-command; \"sim help\" lists the options).",
                        [](cmd::CommandContext& context, const cmd::Invocation& invocation) {
                          return cmdimpl::run_sim(context, invocation);
                        }};
  return !registry.add(std::move(spec)).has_value();
}

bool wait_for_jobs(Session& session, std::optional<std::chrono::milliseconds> timeout) {
  if (session.engine == EngineStatus::unknown) {
    return false;  // no `sim` call configured the jobs: nothing ran
  }
  const auto deadline = timeout ? std::chrono::steady_clock::now() + *timeout
                                : std::chrono::steady_clock::time_point::max();
  const auto ids = session.jobs.ids();
  const auto pending = [&] {
    return std::any_of(ids.begin(), ids.end(), [&](const JobId& id) {
      const auto state = session.jobs.state(id);
      return state && !cmdimpl::is_final(*state);
    });
  };
  while (pending() && std::chrono::steady_clock::now() < deadline) {
    session.jobs.poll_for(std::chrono::milliseconds(5));
  }
  store_finished_jobs(session);
  return std::any_of(ids.begin(), ids.end(),
                     [&](const JobId& id) { return session.jobs.state(id) == JobState::failed; });
}

}  // namespace hefesto::sim

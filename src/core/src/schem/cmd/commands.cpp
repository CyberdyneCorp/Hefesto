// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `schematic` dispatcher (capability schematic-command "Command and
// option matching", "Subcommand table", "Return values and errors in
// scripts"): option matching, the active-document check, EDIT's handlers
// first, then CMD's, else CORE-NOTIMPL-007.
//
// Owner: CMD.

#include "hefesto/schem/cmd/commands.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/schem/edit/operations.hpp"
#include "hefesto/schem/not_implemented.hpp"
#include "hefesto/schem/sim/simulate.hpp"
#include "internal.hpp"

namespace hefesto::schem {

namespace {

using namespace cmdimpl;

std::vector<std::string_view> option_names() {
  std::vector<std::string_view> names;
  for (const SchematicOption& option : schematic_options()) names.push_back(option.name);
  return names;
}

const cmd::Handler* edit_handler(std::string_view option) {
  for (const EditOperation& operation : edit_operations()) {
    if (operation.option == option) return &operation.handler;
  }
  return nullptr;
}

cmd::CommandResult run_option(cmd::CommandContext& ctx, const cmd::Invocation& inv, const SchematicOption& option) {
  editor::EditorState& editor = *ctx.editor();
  if (option.needs_document && active_document(editor.schem) == nullptr) return no_document();
  if (const cmd::Handler* handler = edit_handler(option.name)) {
    cmd::Invocation forwarded = inv;
    forwarded.args.front() = std::string{option.name};
    return (*handler)(ctx, forwarded);
  }
  if (const OptionHandler handler = cmd_handler(option.name)) {
    const std::span<const std::string> args(inv.args.begin() + 1, inv.args.end());
    return handler(ctx, editor.schem, args);
  }
  // annotate and probe need simulation results (schematic-command
  // "Subcommand table", paragraph "Options that need the simulator"; task
  // 16.2). `simulate` runs since M9 R5 (option_simulate).
  static constexpr std::array<std::string_view, 2> kNeedSimulator{"annotate", "probe"};
  const bool m9 = std::ranges::find(kNeedSimulator, option.name) != kNeedSimulator.end();
  return fail(not_implemented("schematic " + std::string{option.name} + (m9 ? " (M9)" : "")));
}

// With xschem-compat ON and no editor attached, what a symbol generator
// writes on stderr goes to the process's stderr as written (schematic-symbols-
// and-libraries "Symbol generators", paragraph "Standard error"); otherwise
// the symbol cache reports it as SCHEM-LIB-013 warnings.
void route_generator_stderr(cmd::CommandContext& ctx, Session& session) {
  cmd::ScriptSession* script = &ctx.session();
  if (!ctx.project().compat.xschem_compat || ctx.editor_attached() || !script->write_stderr) {
    session.symbols.set_generator_stderr(nullptr);
    return;
  }
  session.symbols.set_generator_stderr([script](std::string_view text) {
    if (script->write_stderr) script->write_stderr(text);
  });
}

cmd::CommandResult schematic(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  const auto editor = cmd::require_editor(ctx);
  if (!editor) return fail(editor.error());
  Session& session = editor.value()->schem;
  session.compat = &ctx.project().compat;
  session.files = &ctx.services().files;
  session.script = &ctx.session();
  route_generator_stderr(ctx, session);
  if (const script::Interpreter* interp = editor.value()->script.interp.get()) {
    (void)follow_script_library_path(*interp, session, ctx.services().files);
  }
  if (inv.args.empty()) return option_help(ctx, session, {});
  const std::vector<std::string_view> names = option_names();
  const auto index = match_keyword(inv.args.front(), names);
  if (!index) return fail(index.error());
  return run_option(ctx, inv, schematic_options()[index.value()]);
}

}  // namespace

std::optional<diag::Diagnostic> register_schematic_command(cmd::CommandRegistry& registry) {
  return registry.add(cmd::CommandSpec{"schematic", "schematic option ?arg ...?",
                                       "Schematic capture: open, edit, netlist and save xschem-compatible "
                                       "schematics and symbols (\"schematic help\" lists the options).",
                                       schematic});
}

namespace cmdimpl {

cmd::CommandResult option_help(cmd::CommandContext& /*ctx*/, Session& /*session*/, std::span<const std::string> args) {
  if (!args.empty()) return usage("help");
  std::string text;
  for (const SchematicOption& option : schematic_options()) {
    text += option.syntax;
    text += '\n';
  }
  text.pop_back();
  return cmd::CommandResult::success(std::move(text));
}

// `simulate [-wait] [-corner <name>]` (Subcommand table row `simulate`; M9
// R5, task 16.1): the deck of the active testbench, as `schematic deck`
// builds it in the session's netlist environment (its warnings are
// emitted), runs as a `schematic <file>` source (schem/sim/simulate.hpp).
// The result is the job id; with `-wait` the call returns when the job
// ended and fails with SCHEM-SIM-005 when it did not complete.
cmd::CommandResult option_simulate(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-wait", false}, FlagSpec{"-corner", true}};
  const auto parsed = parse_args(args, kFlags, "simulate");
  if (!parsed) return fail(parsed.error());
  if (!parsed.value().positional.empty()) return usage("simulate");
  const cmd::CommandResult deck = option_deck(ctx, session, {});
  if (!deck.ok()) return deck;
  SimulateRequest request;
  request.wait = parsed.value().has(0);
  request.corner = parsed.value().flags[1].value_or(std::string{});
  request.pdk = active_pdk(ctx, session);
  Deck built;
  built.text = deck.value.to_string();
  const auto job = simulate(ctx, active_document(session)->document, built, request);
  if (!job.ok()) return fail(job.error());
  return cmd::CommandResult::success(job.value());
}

OptionHandler cmd_handler(std::string_view option) {
  struct Entry {
    std::string_view name;
    OptionHandler handler;
  };
  static constexpr Entry kHandlers[] = {
      {"check", option_check},     {"close", option_close},
      {"deck", option_deck},       {"export", option_export},
      {"getprop", option_getprop}, {"help", option_help},
      {"instances", option_instances}, {"netlist", option_netlist},
      {"new", option_new},         {"open", option_open},
      {"path", option_path},       {"pdk", option_pdk},
      {"reload", option_reload},   {"reload_symbols", option_reload_symbols},
      {"resolve", option_resolve}, {"save", option_save},
      {"simulate", option_simulate}, {"vector", option_vector},
  };
  const auto* found = std::find_if(std::begin(kHandlers), std::end(kHandlers),
                                   [option](const Entry& entry) { return entry.name == option; });
  return found == std::end(kHandlers) ? nullptr : found->handler;
}

}  // namespace cmdimpl

}  // namespace hefesto::schem

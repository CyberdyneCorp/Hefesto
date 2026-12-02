// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `schematic` options that use simulation results (capability
// schematic-command "Subcommand table" rows `simulate`, `annotate` and
// `probe`; capability schematic-simulation-integration "Schematic circuit
// source", "Operating-point annotation", "Waveform cross-probing").
//
// `simulate` moved here from commands.cpp in M9 R7: it builds the deck
// itself (in the session's netlist environment, as `deck` does) so that the
// deck's capture points reach the prepared deck (PreparedDeck::captures);
// `deck` returned only the text, which lost them.
//
// Added in M9 R7 (SCHEMSIM, task 16.2). Owner: SCHEMSIM.

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/schem/cmd/session_environment.hpp"
#include "hefesto/schem/sim/annotate.hpp"
#include "hefesto/schem/sim/deck.hpp"
#include "hefesto/schem/sim/simulate.hpp"
#include "hefesto/ui/state.hpp"
#include "internal.hpp"

namespace hefesto::schem::cmdimpl {

namespace {

constexpr std::string_view kRawCode = "SCHEM-SIM-006";

bool interrupt_requested(const cmd::CommandContext& ctx) {
  const editor::EditorState* editor = ctx.editor();
  return editor != nullptr && ui::state(*editor).interrupt_pending.load();
}

cmd::CommandResult netlist_interrupted() {
  return fail(kNetlistInterrupted, "schematic: the netlist run was interrupted; no file is written");
}

// The deck of the active document, as `schematic deck` builds it (the
// session's netlist environment), its warnings emitted.
diag::Outcome<Deck> active_deck(cmd::CommandContext& ctx, Session& session) {
  const Document& top = active_document(session)->document;
  std::optional<diag::Outcome<Deck>> deck;
  session_environment(ctx, session)(session.symbols, top.path.parent_path(), [&](const NetlistEnvironment& env) {
    deck.emplace(build_deck(env, top, DeckOptions{}, ctx.project().compat));
  });
  if (deck->ok()) {
    for (const diag::Diagnostic& d : deck->value().diagnostics) ctx.emit(d);
  }
  return std::move(*deck);
}

// The hierarchy path the active document is shown at.
HierPath current_path(const Session& session) {
  HierPath path;
  for (const HierFrame& frame : session.edit.hierarchy) path.elements.push_back(frame.element);
  return path;
}

// The stored result `annotate on [<job>]` reads: the job's, else the last
// `schematic simulate -wait` result, else the newest stored job's.
std::optional<platform::Path> annotation_source(const editor::EditorState& editor, const Session& session,
                                                const std::optional<std::string>& job) {
  if (job) return stored_result_path(editor.sim, *job);
  if (!session.last_simulation_result.empty()) return session.last_simulation_result;
  if (!editor.sim.stored_jobs.empty()) return stored_result_path(editor.sim, editor.sim.stored_jobs.back());
  return std::nullopt;
}

// The trace of one selected object: `v(<vector name>)` for a wire, label
// or port, `i(<device>)` for any other instance.
std::string selected_trace(const Session& session, const Document& document, const HierPath& path,
                           const ObjectRef& object) {
  if (object.kind == ObjectKind::wire) {
    const std::string net = wire_net(session, document, object.index);
    return net.empty() ? std::string{} : "v(" + vector_name(session, path, net) + ")";
  }
  if (object.kind != ObjectKind::instance || object.index >= document.instances.size()) return {};
  if (const std::string net = single_pin_net(session, document, object.index); !net.empty()) {
    return "v(" + vector_name(session, path, net) + ")";
  }
  return "i(" + spice_get_scope(session, path, document, object.index).device + ")";
}

}  // namespace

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
  if (interrupt_requested(ctx)) return netlist_interrupted();
  const diag::Outcome<Deck> deck = active_deck(ctx, session);
  if (interrupt_requested(ctx)) return netlist_interrupted();
  if (!deck.ok()) return fail(deck.error());
  SimulateRequest request;
  request.wait = parsed.value().has(0);
  request.corner = parsed.value().flags[1].value_or(std::string{});
  request.pdk = active_pdk(ctx, session);
  const auto job = simulate(ctx, active_document(session)->document, deck.value(), request);
  if (!job.ok()) return fail(job.error());
  return cmd::CommandResult::success(job.value());
}

// `annotate on [<job>]|off` (M9 R7, task 16.2): `on` shows the operating
// point of the job's stored result (default: the last `simulate -wait`
// job, else the newest stored job) and returns the job id; `off` hides it.
// A result that cannot be read, or that is not an `op` plot, raises
// SCHEM-SIM-006 and keeps the annotation shown before.
cmd::CommandResult option_annotate(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  if (args.size() == 1 && args[0] == "off") {
    session.annotation.reset();
    return cmd::CommandResult::success();
  }
  if (args.empty() || args.size() > 2 || args[0] != "on") return usage("annotate");
  const std::optional<std::string> job = args.size() == 2 ? std::optional{args[1]} : std::nullopt;
  const auto source = annotation_source(*ctx.editor(), session, job);
  if (!source) return fail(kRawCode, "schematic annotate: no simulation results to annotate");
  auto loaded = read_raw_results(ctx.services().files, *source, "");
  if (!loaded.ok()) return fail(loaded.error());
  auto values = op_values(std::move(loaded).value());
  if (!values.ok()) return fail(values.error());
  session.annotation = std::make_shared<const OpValues>(std::move(values).value());
  return cmd::CommandResult::success(job.value_or(source->parent_path().filename().generic_string()));
}

// `probe [<net>|-selection]` (M9 R7, task 16.2): the traces of a net of
// the level shown (`v(<vector name>)`), or of the selected objects (a
// wire, label or port: its net's; any other instance: `i(<device>)`), in
// selection order. The waveform viewer that adds them is the desktop's
// (task 17.2).
cmd::CommandResult option_probe(cmd::CommandContext& /*ctx*/, Session& session, std::span<const std::string> args) {
  if (args.size() > 1) return usage("probe");
  const HierPath path = current_path(session);
  if (args.size() == 1 && args[0] != "-selection") {
    return cmd::CommandResult::success("v(" + vector_name(session, path, args[0]) + ")");
  }
  const OpenDocument& open = *active_document(session);
  cmd::Value::List traces;
  const auto selection = session.edit.selections.find(open.id);
  if (selection != session.edit.selections.end()) {
    for (const ObjectRef& object : selection->second) {
      if (std::string trace = selected_trace(session, open.document, path, object); !trace.empty()) {
        traces.emplace_back(std::move(trace));
      }
    }
  }
  return cmd::CommandResult::success(cmd::Value{std::move(traces)});
}

}  // namespace hefesto::schem::cmdimpl

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `iroute` command: dispatch and help (capability router-maze-iroute
// "iroute availability and dispatch", "iroute help"; design D12). Without
// an irouter style every invocation reports Magic's missing-style error.
// The first argument is matched as Magic's LookupStruct does (exact match
// first, then a unique prefix, letters without case). At verbosity 0 the
// report text of the command is dropped (Magic's TxPrintOff), errors are
// still shown. As in Magic's Tcl build the command returns normally after
// its own errors (TxError text, an empty result), so `catch` gives 0.
// `iroute route` and the bare `iroute` are task 11.2 (R3) and fail with
// CORE-NOTIMPL-010 meanwhile.
//
// Ported from Magic VLSI 8.3.694 irouter/irCommand.c (IRCommand,
// irHelpCmd, irSubcommands), Copyright (C) 1987, 1990 Michael H. Arnold,
// Walter S. Scott and the Regents of the University of California (see
// THIRD_PARTY_NOTICES.md).
//
// Owner: IROUTE.

#include "hefesto/route/iroute/commands.hpp"

#include <array>
#include <string>
#include <utility>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/route/not_implemented.hpp"
#include "route/iroute/internal.hpp"

namespace hefesto::route {

namespace {

using iroute_detail::Console;
using iroute_detail::Request;

using Handler = cmd::CommandResult (*)(Request&);

cmd::CommandResult help_cmd(Request& q);

cmd::CommandResult route_cmd(Request& /*q*/) {
  return cmd::CommandResult::failure(not_implemented("iroute route"));
}

/// Magic's irSubcommands: name, procedure, comment, usage.
struct Subcommand {
  std::string_view name;
  Handler handler;
  std::string_view comment;
  std::string_view usage;
};

constexpr std::array<Subcommand, 10> kSubcommands = {{
    {"contacts", iroute_detail::contacts_cmd, "set route-contact parameters",
     "contacts [type] [parameter] [value1] ... [valuen]\n\t(can use '*' for type or parameter)"},
    {"help", help_cmd, "summarize iroute subcommands", "help [subcommand]"},
    {"layers", iroute_detail::layers_cmd, "set route-layer parameters",
     "layers [type] [parameter] [value1] ... [valuen]\n\t(can use '*' for type or parameter)"},
    // Magic's usage omits -timeout (Q-LEGACY-46 (4), replicate).
    {"route", route_cmd, "connect point to node(s)",
     "route [options]\n"
     "\t-sLayers layers = layers route may start on.\n"
     "\t-sCursor = start route at cursor (DEFAULT)\n"
     "\t-sLabel name = start route at label of given name\n"
     "\t-sPoint x y = start route at given coordinates\n"
     "\t-dLayers layers = layers route may end on.\n"
     "\t-dBox = route to box (DEFAULT)\n"
     "\t-dLabel name = route to label of given name\n"
     "\t-dRect xbot ybot xtop ytop =  route to rectangle of given coordinates\n"
     "\t-dSelection = route to selection"},
    {"saveParameters", iroute_detail::save_parameters_cmd,
     "write out all irouter parameters\n\t(can be read back with :source)", "saveParameters <filename>"},
    {"search", iroute_detail::search_cmd, "set parameters controlling the internal search for routes",
     "search [searchParameter] [value]"},
    {"spacings", iroute_detail::spacings_cmd, "set minimum spacing between route-type and arbitrary type",
     "spacings [route-type] [type] [spacing] ... [typen spacingn]\n"
     "\t(types can be 'SUBCELL', spacing can be 'nil')\n"
     "iroute spacings CLEAR\n"
     "\t(sets all spacings to nil)"},
    {"verbosity", iroute_detail::verbosity_cmd, "control the amount of messages printed",
     "verbosity [level]\n\t(0 = errors and warnings only, 1 = brief, 2 = lots of statistics)"},
    {"version", iroute_detail::version_cmd, "identify irouter version", "version"},
    {"wizard", iroute_detail::wizard_cmd, "set miscellaneous parameters", "wizard [wizardParameter] [value]"},
}};

constexpr std::array<std::string_view, 10> kNames = {"contacts", "help",      "layers",   "route",   "saveParameters",
                                                     "search",   "spacings", "verbosity", "version", "wizard"};

/// "Ambiguous ..." or "Unrecognized ..." plus the list, for `word`.
void bad_subcommand(Console& out, int which, std::string_view word) {
  if (which == -1) {
    out.error(iroute_detail::kSubcommand, "Ambiguous iroute subcommand: \"" + std::string{word} + "\"");
    return;
  }
  std::string valid = "Valid iroute irSubcommands are:  ";
  for (const std::string_view name : kNames) {
    valid += " ";
    valid += name;
  }
  out.error(iroute_detail::kSubcommand, "Unrecognized iroute subcommand: \"" + std::string{word} + "\"");
  out.error(iroute_detail::kSubcommand, std::move(valid));
}

cmd::CommandResult help_cmd(Request& q) {
  if (q.argc() == 2) {
    std::string text = "\niroute - route from cursor to box\n\n";
    for (const Subcommand& s : kSubcommands) {
      text += "iroute " + std::string{s.name} + " - " + std::string{s.comment} + "\n";
    }
    q.out.print(text + "\niroute help <subcmd> - print usage info for subcommand.\n\n");
    return cmd::CommandResult::success();
  }
  const int which = iroute_detail::lookup(q.argv(2), kNames);
  if (which < 0) {
    bad_subcommand(q.out, which, q.argv(2));
    return cmd::CommandResult::success();
  }
  const Subcommand& s = kSubcommands[static_cast<std::size_t>(which)];
  q.out.print("\niroute " + std::string{s.name} + " - " + std::string{s.comment} + "\n");
  q.out.print("\nusage:\niroute " + std::string{s.usage} + "\n");
  return cmd::CommandResult::success();
}

/// The derived style's notice (router-maze-iroute "Derived irouter
/// style"): printed by the first `iroute` of the session that uses it.
void derived_notice(IrouteSession& session, Console& out) {
  if (session.irouter->derived && !session.derived_notice_shown) {
    session.derived_notice_shown = true;
    out.print("Using the irouter style derived from the technology's lef section.\n");
  }
}

cmd::CommandResult run_iroute(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  diag::Outcome<editor::EditorState*> found = cmd::require_editor(ctx);
  if (!found.ok()) {
    return cmd::CommandResult::failure(found.error());
  }
  editor::EditorState& editor = *found.value();
  IrouteSession& session = editor.iroute;
  if (!session.irouter || !editor.technology) {
    Console out(ctx.sink(), false);
    out.error(iroute_detail::kNoStyle, "Need irouter style in mzrouter section of technology file to use irouter.");
    return cmd::CommandResult::success();
  }
  Console out(ctx.sink(), session.irouter->verbosity == 0);
  derived_notice(session, out);
  Request q{ctx, editor, *editor.technology, session, *session.irouter, out, inv, ctx.project().compat.magic_compat};
  if (inv.args.empty()) {
    out.finish();
    return cmd::CommandResult::failure(not_implemented("iroute (route from the cursor to the box)"));
  }
  const int which = iroute_detail::lookup(inv.args[0], kNames);
  if (which < 0) {
    bad_subcommand(out, which, inv.args[0]);
    return cmd::CommandResult::success();
  }
  cmd::CommandResult result = kSubcommands[static_cast<std::size_t>(which)].handler(q);
  out.finish();
  return result;
}

}  // namespace

bool register_iroute_commands(cmd::CommandRegistry& registry) {
  cmd::CommandSpec spec{
      "iroute", "iroute [cmd [args]]",
      "Routes point to point with the maze router and sets its parameters (capability router-maze-iroute).",
      run_iroute};
  return !registry.add(std::move(spec)).has_value();
}

}  // namespace hefesto::route

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The command handler of a plugin command and `run_command` from plugins
// (see handler.hpp). Owner: CMD (openspec/changes/m13-plugins design D3,
// D9, D10).

#include "hefesto/plugin/bridge/handler.hpp"

#include <span>
#include <string>
#include <utility>

#include "hefesto/cmd/command_log.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/plugin/bridge/args.hpp"
#include "hefesto/plugin/bridge/codes.hpp"
#include "hefesto/plugin/bridge/result.hpp"
#include "hefesto/plugin/perm/codes.hpp"
#include "hefesto/plugin/perm/command_class.hpp"
#include "hefesto/ui/line.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::plugin::bridge {

namespace {

hefesto::cmd::CommandResult raised_with(hefesto::diag::Diagnostic error, std::vector<hefesto::diag::Diagnostic> plugin_diagnostics) {
  hefesto::cmd::CommandResult result;
  result.status = hefesto::cmd::Status::failed;
  result.raises = true;  // the script caller receives an error in both strict modes
  result.diagnostics = std::move(plugin_diagnostics);
  result.diagnostics.push_back(std::move(error));
  return result;
}

// What a failure did to the command's edits, for its diagnostic.
std::string edits_note(bool mutates, bool rolled_back) {
  if (!rolled_back) {
    return "; its edits could not be undone because a command it ran cleared the undo history";
  }
  return mutates ? "; its edits were undone" : "";
}

// The call itself, inside the command's undo group: rolled back unless the
// plugin answered HF_OK with a result within its caps.
hefesto::cmd::CommandResult call_plugin(const CommandDesc& desc, const PluginInvoke& invoke, const ArgList& args,
                               hefesto::cmd::CommandContext& context, const hefesto::cmd::Invocation& logged) {
  editor::EditorState* editor = context.editor();
  const bool compat = context.project().compat.magic_compat;
  std::optional<undo::StepMark> mark;
  if (editor != nullptr) {
    mark = editor->undo.mark();
  }
  PluginReply reply = invoke(args, context);
  const bool succeeded = reply.ok && reply.value.ok();
  bool rolled_back = true;
  if (editor != nullptr && mark) {
    if (succeeded) {
      (void)editor->undo.merge_since(*mark, undo::command_label(logged.name, logged.args));
    } else {
      rolled_back = roll_back_since(*editor, *mark, compat);
    }
  }
  if (!reply.ok) {
    return raised_with(hefesto::diag::make(codes::kCommandFailed, desc.full_name() + " failed with status " +
                                                             std::to_string(reply.status) +
                                                             edits_note(desc.mutates, rolled_back)),
                       std::move(reply.diagnostics));
  }
  if (!reply.value.ok()) {
    hefesto::diag::Diagnostic error = reply.value.error();
    error.text += edits_note(false, rolled_back);
    return raised_with(std::move(error), std::move(reply.diagnostics));
  }
  hefesto::cmd::CommandResult result = hefesto::cmd::CommandResult::success(std::move(reply.value).value());
  result.diagnostics = std::move(reply.diagnostics);
  return result;
}

}  // namespace

bool roll_back_since(editor::EditorState& editor, const undo::StepMark& mark, bool magic_compat) {
  undo::UndoLog& log = editor.undo;
  if (log.mark().generation != mark.generation) {
    return false;  // the history the mark points into is gone
  }
  if (log.merge_since(mark, "plugin rollback") == 0) {
    return true;
  }
  (void)log.undo(editor, 1, magic_compat);
  log.discard_redo();  // a failed command leaves nothing to redo
  return true;
}

hefesto::cmd::Handler make_command_handler(Session& session, CommandDesc desc, PluginInvoke invoke) {
  return [&session, desc = std::move(desc), invoke = std::move(invoke)](hefesto::cmd::CommandContext& context,
                                                                        const hefesto::cmd::Invocation& invocation) {
    const ParseContext parse{context.editor(), context.project().compat.magic_compat};
    auto args = parse_args(desc.schema, std::span<const std::string>{invocation.args}, parse);
    if (!args.ok()) {
      hefesto::diag::Diagnostic error = args.error();
      error.text = desc.full_name() + ": " + error.text;
      return raised_with(std::move(error), {});
    }
    hefesto::cmd::Invocation logged = canonical_invocation(desc, args.value(), invocation);
    const Session::Callback callback{session};
    hefesto::cmd::CommandResult result = call_plugin(desc, invoke, args.value(), context, logged);
    result.logged_as = std::move(logged);
    return result;
  };
}

std::optional<hefesto::diag::Diagnostic> register_plugin_command(hefesto::cmd::CommandRegistry& registry, Session& session,
                                                        CommandDesc desc, PluginInvoke invoke) {
  hefesto::cmd::CommandSpec spec;
  spec.name = desc.full_name();
  spec.synopsis = desc.synopsis.empty() ? spec.name : desc.synopsis;
  spec.help = desc.help;
  spec.handler = make_command_handler(session, std::move(desc), std::move(invoke));
  return registry.add(std::move(spec), hefesto::cmd::kScriptClient);
}

namespace {

RunOutcome refuse(RunStatus status, std::string_view code, std::string text) {
  return RunOutcome{status, hefesto::cmd::CommandResult::failure(hefesto::diag::make(code, std::move(text)))};
}

// The one command of `line`, or why there is none.
std::optional<hefesto::cmd::Invocation> single_command(std::string_view line) {
  ui::SplitLine split = ui::split_command_line(line);
  if (split.unmatched_quote || split.commands.size() != 1 || split.commands.front().empty()) {
    return std::nullopt;
  }
  std::vector<std::string>& words = split.commands.front();
  hefesto::cmd::Invocation invocation;
  invocation.name = std::move(words.front());
  invocation.args.assign(std::make_move_iterator(words.begin() + 1), std::make_move_iterator(words.end()));
  invocation.origin = hefesto::cmd::Origin::plugin;
  return invocation;
}

// Commands a plugin may not run where it runs now (PLUGIN-SEC-001):
//  - `undo` and `redo` inside a callback or a nested run_command: they move
//    the history the callback's undo group (and its rollback) is built on,
//    so one plugin command could undo a user step or escape its rollback;
//  - anything but a `read`-class command inside an exporter, which only
//    reads the design.
std::optional<hefesto::diag::Diagnostic> scope_refusal(const Session& session, const hefesto::cmd::Invocation& invocation,
                                                       const ClassVerdict& verdict) {
  const bool history = invocation.name == "undo" || invocation.name == "redo";
  if (history && (session.in_callback() || session.depth() > 0)) {
    return hefesto::diag::make(hefesto::plugin::codes::kSecPermission,
                               invocation.name + " is refused inside a plugin callback: it would move the undo "
                                                 "history the callback's own undo group is built on");
  }
  if (session.read_only() && !verdict.read) {
    return hefesto::diag::make(hefesto::plugin::codes::kSecPermission,
                               invocation.name + " is refused inside an exporter: an exporter only reads the design");
  }
  return std::nullopt;
}

// Runs `invocation`; a read-class command runs under perm::ReadGuard and is
// rolled back (denied) when it changed the design. A nested command
// (`nested`) counts one run_command level and is left out of the replay
// history; a posted one is a top-level command and is logged.
RunOutcome execute(Session& session, const hefesto::cmd::Invocation& invocation, bool read, bool magic_compat,
                   bool nested) {
  hefesto::cmd::Dispatcher& dispatcher = *session.dispatcher();
  editor::EditorState* editor = session.editor();
  std::optional<perm::ReadGuard> guard;
  std::optional<undo::StepMark> mark;
  if (read && editor != nullptr) {
    guard.emplace(editor->undo);
    mark = editor->undo.mark();
  }
  RunOutcome outcome;
  if (nested) {
    const Session::Level level{session};
    const hefesto::cmd::ReplayedByOuterCommand not_logged;  // the plugin command's canonical line replays it
    outcome.result = dispatcher.execute(invocation);
  } else {
    outcome.result = dispatcher.execute(invocation);
  }
  outcome.status = outcome.result.ok() ? RunStatus::ok : RunStatus::failed;
  if (guard && guard->violated(editor->undo)) {
    (void)roll_back_since(*editor, *mark, magic_compat);
    return RunOutcome{RunStatus::denied, hefesto::cmd::CommandResult::failure(perm::misclassified(invocation.name))};
  }
  return outcome;
}

// The checks run_command and run_posted share: thread, session, depth (for
// a nested call), one command, a known command. Either the invocation or
// why there is none.
struct Prepared {
  std::optional<hefesto::cmd::Invocation> invocation;
  RunOutcome refusal;
};

Prepared prepare(const Session& session, std::string_view line, bool nested) {
  if (!session.on_command_thread()) {
    return {std::nullopt, refuse(RunStatus::wrong_thread, codes::kWrongThread,
                                 "run_command was called from a thread other than the command thread; nothing ran")};
  }
  hefesto::cmd::Dispatcher* dispatcher = session.dispatcher();
  if (dispatcher == nullptr) {
    return {std::nullopt,
            refuse(RunStatus::no_session, codes::kRunRefused, "run_command: no session is attached; nothing ran")};
  }
  if (nested && session.depth() >= kMaxRunCommandDepth) {
    return {std::nullopt,
            refuse(RunStatus::recursion, codes::kRecursion, "run_command nested deeper than 16 levels; nothing ran")};
  }
  std::optional<hefesto::cmd::Invocation> invocation = single_command(line);
  if (!invocation) {
    return {std::nullopt,
            refuse(RunStatus::refused, codes::kRunRefused, "run_command takes exactly one command; nothing ran")};
  }
  const hefesto::cmd::CommandLookup found = dispatcher->registry().resolve(invocation->name, dispatcher->client(),
                                                                           true, hefesto::cmd::NameLookup::exact);
  if (found.status != hefesto::cmd::LookupStatus::found) {
    return {std::nullopt, RunOutcome{RunStatus::not_found,
                                     hefesto::cmd::CommandResult::failure(hefesto::diag::make(
                                         codes::kRunRefused, hefesto::cmd::invalid_command_name(invocation->name)))}};
  }
  return {std::move(invocation), {}};
}

}  // namespace

RunOutcome run_command(Session& session, std::string_view line, const ClassCheck& check, bool magic_compat) {
  if (!session.on_command_thread() && session.on_delegate_thread()) {
    // An exporter on its worker (Q-PLUGIN-51): the waiting command thread runs the call.
    RunOutcome outcome;
    session.call_on_command_thread([&] { outcome = run_command(session, line, check, magic_compat); });
    return outcome;
  }
  Prepared prepared = prepare(session, line, true);
  if (!prepared.invocation) {
    return std::move(prepared.refusal);
  }
  const hefesto::cmd::Invocation& invocation = *prepared.invocation;
  ClassVerdict verdict = check ? check(invocation) : ClassVerdict{};
  if (!verdict.refusal) {
    verdict.refusal = scope_refusal(session, invocation, verdict);
  }
  if (verdict.refusal) {
    return RunOutcome{RunStatus::denied, hefesto::cmd::CommandResult::failure(*verdict.refusal)};
  }
  if (!session.take_command()) {
    return refuse(RunStatus::limit, codes::kTooManyCommands,
                  "the callback ran more than 1000000 commands; nothing more runs");
  }
  return execute(session, invocation, verdict.read, magic_compat, true);
}

RunOutcome run_posted(Session& session, std::string_view line, std::string_view origin, const ClassCheck& check,
                      bool magic_compat) {
  Prepared prepared = prepare(session, line, false);
  if (!prepared.invocation) {
    return std::move(prepared.refusal);
  }
  hefesto::cmd::Invocation& invocation = *prepared.invocation;
  invocation.source = hefesto::diag::SourceLocation{std::string{origin}, 0};
  const ClassVerdict verdict = check ? check(invocation) : ClassVerdict{};
  if (verdict.refusal) {
    return RunOutcome{RunStatus::denied, hefesto::cmd::CommandResult::failure(*verdict.refusal)};
  }
  return execute(session, invocation, verdict.read, magic_compat, false);
}

}  // namespace hefesto::plugin::bridge

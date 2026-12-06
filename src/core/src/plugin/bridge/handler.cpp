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

#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/plugin/bridge/args.hpp"
#include "hefesto/plugin/bridge/codes.hpp"
#include "hefesto/plugin/bridge/result.hpp"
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
  if (editor != nullptr && mark) {
    if (succeeded) {
      (void)editor->undo.merge_since(*mark, undo::command_label(logged.name, logged.args));
    } else {
      roll_back_since(*editor, *mark, compat);
    }
  }
  if (!reply.ok) {
    return raised_with(hefesto::diag::make(codes::kCommandFailed, desc.full_name() + " failed with status " +
                                                             std::to_string(reply.status) +
                                                             (desc.mutates ? "; its edits were undone" : "")),
                       std::move(reply.diagnostics));
  }
  if (!reply.value.ok()) {
    return raised_with(reply.value.error(), std::move(reply.diagnostics));
  }
  hefesto::cmd::CommandResult result = hefesto::cmd::CommandResult::success(std::move(reply.value).value());
  result.diagnostics = std::move(reply.diagnostics);
  return result;
}

}  // namespace

void roll_back_since(editor::EditorState& editor, const undo::StepMark& mark, bool magic_compat) {
  undo::UndoLog& log = editor.undo;
  if (log.merge_since(mark, "plugin rollback") == 0) {
    return;
  }
  (void)log.undo(editor, 1, magic_compat);
  log.discard_redo();  // a failed command leaves nothing to redo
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

// Runs `invocation`; a read-class command runs under perm::ReadGuard and is
// rolled back (denied) when it changed the design.
RunOutcome execute(Session& session, const hefesto::cmd::Invocation& invocation, bool read, bool magic_compat) {
  hefesto::cmd::Dispatcher& dispatcher = *session.dispatcher();
  editor::EditorState* editor = session.editor();
  std::optional<perm::ReadGuard> guard;
  std::optional<undo::StepMark> mark;
  if (read && editor != nullptr) {
    guard.emplace(editor->undo);
    mark = editor->undo.mark();
  }
  const Session::Level level{session};
  RunOutcome outcome;
  outcome.result = dispatcher.execute(invocation);
  outcome.status = outcome.result.ok() ? RunStatus::ok : RunStatus::failed;
  if (guard && guard->violated(editor->undo)) {
    roll_back_since(*editor, *mark, magic_compat);
    return RunOutcome{RunStatus::denied, hefesto::cmd::CommandResult::failure(perm::misclassified(invocation.name))};
  }
  return outcome;
}

}  // namespace

RunOutcome run_command(Session& session, std::string_view line, const ClassCheck& check, bool magic_compat) {
  if (!session.on_command_thread()) {
    return refuse(RunStatus::wrong_thread, codes::kWrongThread,
                  "run_command was called from a thread other than the command thread; nothing ran");
  }
  hefesto::cmd::Dispatcher* dispatcher = session.dispatcher();
  if (dispatcher == nullptr) {
    return refuse(RunStatus::no_session, codes::kRunRefused, "run_command: no session is attached; nothing ran");
  }
  if (session.depth() >= kMaxRunCommandDepth) {
    return refuse(RunStatus::recursion, codes::kRecursion,
                  "run_command nested deeper than 16 levels; nothing ran");
  }
  std::optional<hefesto::cmd::Invocation> invocation = single_command(line);
  if (!invocation) {
    return refuse(RunStatus::refused, codes::kRunRefused, "run_command takes exactly one command; nothing ran");
  }
  const hefesto::cmd::CommandLookup found = dispatcher->registry().resolve(invocation->name, dispatcher->client(), true,
                                                                  hefesto::cmd::NameLookup::exact);
  if (found.status != hefesto::cmd::LookupStatus::found) {
    return RunOutcome{RunStatus::not_found, hefesto::cmd::CommandResult::failure(hefesto::diag::make(
                                                 codes::kRunRefused, hefesto::cmd::invalid_command_name(invocation->name)))};
  }
  const ClassVerdict verdict = check ? check(*invocation) : ClassVerdict{};
  if (verdict.refusal) {
    return RunOutcome{RunStatus::denied, hefesto::cmd::CommandResult::failure(*verdict.refusal)};
  }
  if (!session.take_command()) {
    return refuse(RunStatus::limit, codes::kTooManyCommands,
                  "the callback ran more than 1000000 commands; nothing more runs");
  }
  return execute(session, *invocation, verdict.read, magic_compat);
}

}  // namespace hefesto::plugin::bridge

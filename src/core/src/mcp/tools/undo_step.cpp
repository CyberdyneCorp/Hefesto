// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// run_with_undo_step: one agent call, one undo step; rolled back on cancel
// or deadline (design D7, Q-AGENT-18, Q-AGENT-21).
//
// Owner: TOOLS root (m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/undo_step.hpp"

#include <utility>

#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/ui/state.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::mcp::tools {

namespace {

// Drops the undone steps (the redo list) when the undo log offers it; the
// log of this release has no public call for it, so the reverted step stays
// redoable until the next recorded change discards it (reported as an open
// item of m11-agent-mcp-server round 1).
template <typename Log>
void drop_redo(Log& log) {
  if constexpr (requires { log.discard_redo(); }) {
    log.discard_redo();
  }
}

// Reverts the steps made since `mark`: they are merged into one, which is
// undone through the `undo` command (its magic-compat rule, notes and
// redisplay), and dropped.
void roll_back(CallContext& context, const undo::StepMark& mark) {
  undo::UndoLog& log = context.editor->undo;
  if (log.merge_since(mark, "MCP rollback") == 0) {
    return;
  }
  if (context.dispatcher != nullptr) {
    cmd::Invocation undo;
    undo.name = "undo";
    undo.origin = cmd::Origin::internal;
    (void)context.dispatcher->execute(undo);
  } else {
    (void)log.undo(*context.editor, 1);
  }
  drop_redo(log);
}

ToolResult stopped_result(StopReason reason, ToolResult partial) {
  diag::Diagnostic error = reason == StopReason::deadline
                               ? diag::make(codes::kTimeLimit,
                                            "The call reached its time limit and was stopped; its edits were undone.")
                               : diag::make(codes::kCancelled, "The call was cancelled; its edits were undone.");
  return ToolResult::error(std::move(error), std::move(partial.diagnostics));
}

}  // namespace

std::string undo_step_name(std::string_view tool, std::string_view client) {
  return "MCP " + std::string{tool} + " (" + std::string{client.empty() ? "client" : client} + ")";
}

ToolResult run_with_undo_step(CallContext& context, std::string_view tool, const std::function<ToolResult()>& fn) {
  if (context.editor == nullptr) {
    ToolResult result = fn();
    return context.stopped() ? stopped_result(context.stop_reason(), std::move(result)) : result;
  }
  const undo::StepMark mark = context.editor->undo.mark();
  ToolResult result = fn();
  if (context.stopped()) {
    // The interrupt that stopped the call must not stop the rollback.
    ui::state(*context.editor).interrupt_pending.store(false);
    roll_back(context, mark);
    return stopped_result(context.stop_reason(), std::move(result));
  }
  if (!result.cells_changed.empty() && context.provenance) {
    context.provenance(context, result.cells_changed);
  }
  (void)context.editor->undo.merge_since(mark, undo_step_name(tool, context.client));
  return result;
}

}  // namespace hefesto::mcp::tools

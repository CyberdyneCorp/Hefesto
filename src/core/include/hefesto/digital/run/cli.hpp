// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --flow-run <design dir> --allow-external-flow [run options]`
// (capability digital-flow-run "Flow commands", "Consent and isolation";
// Q-DIGITAL-11, -68). Runs the flow headless and exits 0 when the run
// succeeded, 10 when it ended failed or completed with errors, 1 for any
// other error. Without `--allow-external-flow` it starts no process and
// exits 1 with DIGITAL-RUN-009. The option is the operator's consent for
// this invocation (nothing is recorded), and nobody can be asked: the
// warnings that the desktop asks to confirm (untested version, PDK commit,
// rerun differences) are printed and the run goes on (Q-DIGITAL-68).
//
// Owner: RUN.

#pragma once

#include <string>

#include "hefesto/diag/sink.hpp"
#include "hefesto/digital/run/session.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::platform {
class FileSystem;
class Clock;
}  // namespace hefesto::platform

namespace hefesto::digital::run {

struct CliFlowRunOptions {
  std::string design;
  bool allow_external_flow = false;
  LaunchOptions options;
};

inline constexpr int kFlowExitSucceeded = 0;
inline constexpr int kFlowExitFailed = 10;
inline constexpr int kFlowExitError = 1;

[[nodiscard]] int run_cli_flow_run(const CliFlowRunOptions& options, editor::EditorState& editor,
                                   platform::FileSystem& fs, platform::Clock& clock, diag::DiagnosticSink& sink);

}  // namespace hefesto::digital::run

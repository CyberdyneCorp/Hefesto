// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-cli --flow-run (run/cli.hpp).
//
// Owner: RUN.

#include "hefesto/digital/run/cli.hpp"

#include <utility>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::digital::run {

namespace {

void emit_all(diag::DiagnosticSink& sink, const std::vector<diag::Diagnostic>& notes) {
  for (const diag::Diagnostic& d : notes) {
    sink.emit(d);
  }
}

diag::Diagnostic info(std::string text) {
  diag::Diagnostic d = diag::make(kRunNote, std::move(text));
  d.severity = diag::Severity::info;
  return d;
}

/// One line per new step, and the counts when they change.
class ProgressPrinter {
 public:
  explicit ProgressPrinter(diag::DiagnosticSink& sink) : sink_(sink) {}

  void operator()(const WatchUpdate& u) {
    if (u.progress.current_ordinal && u.progress.current_ordinal != last_) {
      last_ = u.progress.current_ordinal;
      std::string line = "step " + std::to_string(*last_) + " " +
                         (u.progress.current_id.empty() ? u.progress.current_slug : u.progress.current_id);
      if (u.progress.total) {
        line += " (" + std::to_string(u.progress.finished + u.progress.skipped) + "/" +
                std::to_string(*u.progress.total) + ")";
      }
      sink_.emit(info(line));
    }
    emit_all(sink_, u.notes);
  }

 private:
  diag::DiagnosticSink& sink_;
  std::optional<int> last_;
};

int exit_for(std::string_view status) {
  if (status == status_name(RunStatus::succeeded)) {
    return kFlowExitSucceeded;
  }
  if (status == status_name(RunStatus::failed) || status == status_name(RunStatus::completed_with_errors)) {
    return kFlowExitFailed;
  }
  return kFlowExitError;
}

std::optional<platform::Path> pdk_root(const editor::EditorState& editor) {
  const auto root = editor.settings.effective(app::kPdkRoot);
  return root && !root->value.empty() ? std::optional<platform::Path>{root->value} : std::nullopt;
}

}  // namespace

int run_cli_flow_run(const CliFlowRunOptions& options, editor::EditorState& editor, platform::FileSystem& fs,
                     platform::Clock& clock, diag::DiagnosticSink& sink) {
  if (!options.allow_external_flow) {
    sink.emit(diag::make(codes::kHeadless, "hefesto-cli --flow-run needs --allow-external-flow to run the "
                                           "user's LibreLane installation; no process was started."));
    return kFlowExitError;
  }
  FlowRuntime& runtime = flow_runtime();
  const PdkInventory pdks = read_pdk_inventory(fs, pdk_root(editor));
  // Headless: --allow-external-flow is the consent; warnings are printed, not asked (Q-DIGITAL-68).
  Confirm confirm = [&sink](std::string_view, const std::string& question) {
    diag::Diagnostic d = diag::make(kRunNote, "confirmed by --allow-external-flow: " + question);
    d.severity = diag::Severity::warning;  // a warning the user would have been asked about
    sink.emit(std::move(d));
    return true;
  };
  auto prepared = prepare_run(runtime, PrepareInputs{fs, clock, editor.settings, pdks, platform::Path{options.design},
                                                     options.options, confirm, /*remember=*/false});
  if (!prepared) {
    sink.emit(prepared.error());
    return kFlowExitError;
  }
  emit_all(sink, prepared.value().notes);
  auto launched = launch_run(runtime, fs, clock, prepared.value());
  if (!launched) {
    sink.emit(launched.error());
    return kFlowExitError;
  }
  sink.emit(info("run " + launched.value().tag + " started: " + run_dir(launched.value().design_dir,
                                                                         launched.value().tag).string()));
  auto ended = watch_until_end(runtime, fs, clock, launched.value(), ProgressPrinter{sink});
  if (!ended) {
    sink.emit(ended.error());
    return kFlowExitError;
  }
  sink.emit(info("run " + ended.value().tag + " " + ended.value().status));
  return exit_for(ended.value().status);
}

}  // namespace hefesto::digital::run

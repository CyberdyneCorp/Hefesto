// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What a command handler can reach: platform services, the diagnostic sink
// of the running command, the project settings and the script session.

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_picker.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::cmd {

class CommandRegistry;
class QuitPolicy;

/// Per-interpreter state. In M0 there is one session per CLI run or test;
/// the Tcl binding (X-3) creates one per interpreter.
struct ScriptSession {
  explicit ScriptSession(const settings::ProjectSettings& project) : strict(project.script_strict) {}

  bool strict = false;          // script strict mode for this interpreter
  bool quit_requested = false;  // set by `quit` (the running script stops)
  int exit_status = 0;          // the status `quit` asked for (0-255)
  /// `quit <n>` named exit_status: the front end exits with it as given, 0
  /// included, whatever failed before (app-startup; Q-SCHEM-71).
  bool exit_status_given = false;
  /// What an accepted `quit` does (D-36, hefesto/cmd/quit_policy.hpp); null
  /// is the desktop and CLI policy, ending the session with exit_status.
  /// Not owned; the front end that installs it outlives the session.
  QuitPolicy* quit_policy = nullptr;
  /// Client exit checks (Magic's w_exit), run by `quit` without -noprompt
  /// before the layout client's modified-cells question
  /// (cell::check_cells_written, run by `quit` itself when an editor is
  /// attached); any one returning false cancels the quit. The first color
  /// window installs the unsaved color map check.
  std::vector<std::function<bool()>> exit_checks;
  /// An editor window runs this session (Q-SCHEM-72, approved 2026-11-28):
  /// set once by the desktop's CoreSession; false in hefesto-cli, headless
  /// scripts and background sessions. Commands that ask or place
  /// interactively with an editor (`xschem clear`, `paste`, `saveas`) use
  /// `editor_hooks`; without an editor they keep their headless behaviour.
  bool editor_attached = false;
  /// What a command may ask of the attached editor (no UI types: the front
  /// end installs them). An empty hook cannot be used.
  struct EditorHooks {
    /// Asks `question`; the index of the chosen answer, `default_answer`
    /// when dismissed.
    std::function<std::size_t(std::string_view question, std::span<const std::string> answers,
                              std::size_t default_answer)>
        ask;
    /// The save dialog; the chosen file, nullopt when cancelled.
    std::function<std::optional<platform::Path>(const platform::FilePickerRequest&)> save_file;
    /// Starts the editor's interactive Paste of the schematic clipboard at
    /// the pointer, as its Paste action; false when it cannot start.
    std::function<bool()> paste_at_pointer;
  } editor_hooks;
  /// Raw text for the process's standard output and error, in order with
  /// the diagnostics (xschem's own report lines that are not diagnostics,
  /// e.g. the driver-check report after a failed headless netlist run).
  /// Set by hefesto-cli; empty elsewhere, where the text is dropped.
  std::function<void(std::string_view)> write_stdout;
  std::function<void(std::string_view)> write_stderr;
};

class CommandContext {
 public:
  CommandContext(platform::PlatformServices services, settings::ProjectSettings& project, ScriptSession& session,
                 diag::DiagnosticSink& sink, const CommandRegistry& registry,
                 editor::EditorState* editor = nullptr)
      : services_(services), project_(project), session_(session), sink_(sink), registry_(registry),
        editor_(editor) {}

  [[nodiscard]] platform::PlatformServices& services() noexcept { return services_; }
  [[nodiscard]] settings::ProjectSettings& project() noexcept { return project_; }
  [[nodiscard]] ScriptSession& session() noexcept { return session_; }
  [[nodiscard]] const CommandRegistry& registry() const noexcept { return registry_; }
  /// The M1 session state (technology, cells, windows, ...); nullptr when the
  /// front end runs without one (M0 tests). Handlers that need it fail with
  /// CMD-USAGE-001 "no editor session" when it is absent (cmd::require_editor).
  [[nodiscard]] editor::EditorState* editor() const noexcept { return editor_; }
  /// An editor window runs the session (ScriptSession::editor_attached).
  [[nodiscard]] bool editor_attached() const noexcept { return session_.editor_attached; }

  /// Emits a diagnostic; it is attached to the running command's result.
  void emit(const diag::Diagnostic& diagnostic) { sink_.emit(diagnostic); }
  [[nodiscard]] diag::DiagnosticSink& sink() noexcept { return sink_; }

 private:
  platform::PlatformServices services_;
  settings::ProjectSettings& project_;
  ScriptSession& session_;
  diag::DiagnosticSink& sink_;
  const CommandRegistry& registry_;
  editor::EditorState* editor_;
};

}  // namespace hefesto::cmd

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop scratch session of one MCP connection (capability
// agent-mcp-server "Scratch-session isolation"; agent-architecture "Scratch
// session isolation"; Q-AGENT-20; openspec/changes/m11-agent-mcp-server
// design D15, area contract SCRATCH `ScratchSession{create, apply, discard,
// changed_cells}`):
//
//   - create(): an EditorState of its own, made with the user session's
//     technology, grid, settings, search paths and units, and its own
//     dispatcher over the same command registry, with one layout window.
//     Every user cell is copied in at that moment (cell copy semantics: new
//     definitions with the same names, paint, labels, properties, elements
//     and uses), so the agent sees the user's unsaved edits; the user's
//     cells, files and undo history are never touched by the scratch work.
//   - changed_cells(): the cells the agent changed or created since the
//     copy (or the last apply).
//   - apply(): replaces the user's definitions of the changed cells (and
//     creates the new ones) inside ONE native undo event (layout-undo
//     "Native undo events for Hefesto compound operations"), each applied
//     cell carrying the `HEFESTO_agent` provenance property; one `undo`
//     restores them all and deletes the created ones, `redo` applies again.
//   - discard(): destroys the scratch state.
//
// Copies of cells the agent leaves alone are never applied, so they act as
// the read-only references of the spec.
//
// Owner: SCRATCH (m11-agent-mcp-server design D3).

#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"

namespace hefesto::cmd {
class Dispatcher;
struct ScriptSession;
}
namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::mcp::scratch {

/// What a scratch session is made from: the user's session.
struct ScratchSource {
  editor::EditorState* user = nullptr;            // required
  const cmd::CommandRegistry* commands = nullptr;  // required: the session's commands
  const platform::PlatformServices* services = nullptr;  // required: the session's host services
  settings::ProjectSettings project;              // the session's typed settings (copied)
  /// The file system agent commands of the scratch session see (the
  /// sandbox, wrapped so writes go to the scratch folder); null: the
  /// services' file system.
  platform::FileSystem* tool_files = nullptr;
  /// Installs the host mechanisms of the new state before the cells are
  /// copied (the cell file host, the lock service), as the front end does
  /// for its own session; may be empty.
  std::function<void(editor::EditorState&)> prepare;
};

/// Who applies, for the provenance property and the step name.
struct ApplyOptions {
  std::string client;
  std::string session_id;
  std::chrono::system_clock::time_point time = std::chrono::system_clock::now();
  /// The undo step's name (hefesto-app-ux "Undo history").
  std::string label = "Apply agent changes";
  /// The cells to apply (the scratch review's checked rows); empty: every
  /// changed cell. Names that are not changed are ignored; the changed
  /// cells left out stay changed for a later apply.
  std::vector<std::string> cells;
};

class ScratchSession {
 public:
  ~ScratchSession();
  ScratchSession(const ScratchSession&) = delete;
  ScratchSession& operator=(const ScratchSession&) = delete;

  /// Copies the user's session (see the file comment). CMD-INTERNAL-001
  /// when `source` lacks the user session or the commands.
  [[nodiscard]] static diag::Outcome<std::unique_ptr<ScratchSession>> create(ScratchSource source);

  /// The scratch state and dispatcher the connection's calls run against.
  /// Not valid after discard().
  [[nodiscard]] editor::EditorState& editor();
  [[nodiscard]] cmd::Dispatcher& dispatcher();

  /// The non-internal cells changed or created since the copy or the last
  /// apply, sorted by name.
  [[nodiscard]] std::vector<std::string> changed_cells() const;

  /// Copies the changed cells (or those of `options.cells`) into the user's
  /// session as one undo step and returns their names (empty: nothing
  /// changed, no step). The applied scratch cells then count as unchanged. CMD-INTERNAL-001 after discard().
  [[nodiscard]] diag::Outcome<std::vector<std::string>> apply(const ApplyOptions& options);

  /// "Discard" while the connection stays: every changed cell gets the
  /// user's current content again (a cell the agent created is emptied) and
  /// the scratch undo history is cleared. The state and dispatcher stay the
  /// same objects, so a server that runs calls against them is unaffected.
  void revert();

  /// Drops the scratch state; the session can no longer be used or applied.
  void discard();
  [[nodiscard]] bool discarded() const noexcept { return state_ == nullptr; }

 private:
  struct State;
  explicit ScratchSession(std::unique_ptr<State> state);

  std::unique_ptr<State> state_;
};

}  // namespace hefesto::mcp::scratch

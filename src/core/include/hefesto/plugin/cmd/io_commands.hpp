// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The native `import` and `export` commands for plugin formats (capability
// plugin-api, requirements "Importers and exporters", "Import and export
// commands"; Q-PLUGIN-14, Q-PLUGIN-15):
//
//   import -format <id> <file>          import -list
//   export -format <id> [-cell <name>] <file>          export -list
//
// They accept plugin format ids only (a built-in id fails with
// PLUGIN-IO-001 naming the built-in command). An import runs on the
// command thread as one undo group, rolled back on failure; an export
// writes `<file>.hf-tmp` and renames it over `<file>` only on HF_OK. The
// exporter runs on a background worker (Requirement "Threading rules";
// Q-PLUGIN-51): its snapshot is taken on the command thread first
// (Q-PLUGIN-47), and the command thread waits for it, running the
// exporter's `run_command` calls (read-only scope and own budget,
// Q-PLUGIN-46) on its behalf.
// Files are opened through the command's platform file services (the
// sandboxed file system for scripts), and the plugin never sees a path.
//
// The commands are registered with every other command
// (cmd/all_commands.cpp); the session's plugin runtime attaches its format
// registry and bridge session to the editor with attach().
//
// Owner: IO (openspec/changes/m13-plugins design D3, D11).

#pragma once

#include "hefesto/cmd/registry.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::plugin::bridge {
class Session;
}

namespace hefesto::platform {
class TaskExecutor;
}

namespace hefesto::plugin::io {
class FormatRegistry;
}

namespace hefesto::plugin::io_cmd {

/// What `import` and `export` use of a session's plugin runtime.
struct IoServices {
  io::FormatRegistry* formats = nullptr;
  bridge::Session* session = nullptr;
  /// Runs exporters off the command thread; null: on the command thread.
  platform::TaskExecutor* executor = nullptr;
};

/// Attaches (or, with nullptr, detaches) `services` to `editor`; not
/// owned, must stay alive until detached. Without services the commands
/// know no plugin format.
void attach(const editor::EditorState& editor, IoServices* services);
[[nodiscard]] IoServices* attached(const editor::EditorState* editor);

/// Register `import` and `export` (one line each in cmd/all_commands.cpp).
[[nodiscard]] bool register_import_command(hefesto::cmd::CommandRegistry& registry);
[[nodiscard]] bool register_export_command(hefesto::cmd::CommandRegistry& registry);

}  // namespace hefesto::plugin::io_cmd

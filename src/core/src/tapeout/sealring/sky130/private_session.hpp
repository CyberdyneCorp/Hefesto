// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to tapeout/sealring: the private generation session ("Reference
// generator host mechanics"). An editor with its own technology, command
// dispatcher and project settings on a caller-owned file system (in memory:
// no temporary directory is visible), in which a generator runs the
// reference's Magic steps. The user's session, technology and files are
// never touched. Shared by the sky130 and IHP generators.
// Owner: SKY (used by IHP).

#pragma once

#include <string>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::tapeout::sealring::sky130 {

/// A failure of the private session as TAPEOUT-SEALRING-050 (design D9):
/// `what` names the generation step, the inner code and text are kept.
[[nodiscard]] diag::Diagnostic generation_failed(std::string_view what, const diag::Diagnostic& inner);

class PrivateSession {
 public:
  /// `what` names the generation in failures ("seal ring GDS generation").
  PrivateSession(GenerationHost& host, platform::FileSystem& files, std::string what);

  /// `tech load <tech_file> -noprompt`: the session's own technology, read
  /// from `files`.
  [[nodiscard]] diag::Status load_technology(const platform::Path& tech_file);

  /// One command; its first error as TAPEOUT-SEALRING-050.
  [[nodiscard]] diag::Status run(std::string name, std::vector<std::string> args);

  [[nodiscard]] editor::EditorState& editor() noexcept { return editor_; }

 private:
  std::string what_;
  platform::PlatformServices services_;
  settings::ProjectSettings project_;
  cmd::ScriptSession script_;
  editor::EditorState editor_;
  cmd::Dispatcher dispatcher_;
};

}  // namespace hefesto::tapeout::sealring::sky130

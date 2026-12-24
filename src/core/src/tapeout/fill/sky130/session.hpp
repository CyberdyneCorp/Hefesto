// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to tapeout/fill/sky130: one private session of the tiled fill
// (design D6, "A second technology in-process"): an editor with its own
// technology, command dispatcher and project settings on the flow's file
// system (the TileStore), in which the steps of the generated
// generate_fill.tcl run as the commands Magic runs. The user's session,
// technology and settings are never touched. One per worker.
//
// Owner: SKYFILL.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/fill/api.hpp"

namespace hefesto::tapeout::fill::sky130_detail {

class FillSession {
 public:
  /// `files` is what every command of the session reads and writes.
  FillSession(const FillHost& host, platform::FileSystem& files);
  FillSession(const FillSession&) = delete;
  FillSession& operator=(const FillSession&) = delete;

  /// `tech load <tech_file> -noprompt`, then a null layout window (magic
  /// -dnull). TAPEOUT-FILLGEN-009 naming the file on failure.
  [[nodiscard]] diag::Status load_technology(const platform::Path& tech_file);

  /// One command; its first error as TAPEOUT-FILLGEN-009 naming the step.
  [[nodiscard]] diag::Status run(std::string name, std::vector<std::string> args);
  /// One command whose failure the script catches (`catch {...}`): the
  /// result value when it succeeds, nothing otherwise.
  [[nodiscard]] std::optional<cmd::Value> try_run(std::string name, std::vector<std::string> args);

  [[nodiscard]] editor::EditorState& editor() noexcept { return editor_; }

 private:
  [[nodiscard]] cmd::CommandResult execute(std::string name, std::vector<std::string> args);

  platform::PlatformServices services_;
  settings::ProjectSettings project_;
  cmd::ScriptSession script_;
  editor::EditorState editor_;
  cmd::Dispatcher dispatcher_;
};

}  // namespace hefesto::tapeout::fill::sky130_detail

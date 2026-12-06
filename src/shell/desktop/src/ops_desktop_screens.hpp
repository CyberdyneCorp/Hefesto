// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The m13-operations round-1 desktop screens as one unit the main window
// owns (openspec/changes/m13-operations tasks 15.1-15.3, design D16): the
// first-launch "Privacy and updates" sheet with the NetworkGate every
// network operation of the desktop goes through, Settings > Privacy &
// Updates with the preview sheet, and the New Project wizard. The main
// window calls start() once its window is shown, sync() between frames and
// choose() for a menu item's script (File > "New Project…", Options >
// "Privacy & Updates…"); every line runs through `run` (echoed in the
// console).
//
// Owner: SHELL (openspec/changes/m13-operations/design.md D3).

#pragma once

#include <functional>
#include <memory>
#include <string_view>

#include "onboarding_wizard_window.hpp"
#include "ops_first_launch_sheet.hpp"
#include "ops_menu.hpp"
#include "ops_settings_window.hpp"

namespace hefesto::shell::operations {

/// What the desktop knows at startup (the core's consent resolution and
/// first-launch state, ops::consent::resolve).
struct OpsStartupState {
  bool first_launch_answered = false;
  PrivacyState privacy;
};
using ReadOpsState = std::function<OpsStartupState()>;

/// The state from the core: ops::consent::resolve over the session's
/// settings stack (its user layer), the site file and the first-launch
/// state file of the app state folder. A missing or malformed file counts
/// as absent: the sheet is shown and nothing is sent.
[[nodiscard]] OpsStartupState read_core_ops_state(const editor::EditorState& editor);

class OpsDesktopScreens {
 public:
  /// `read` empty: read_core_ops_state on the session's editor state.
  OpsDesktopScreens(ScreenContext& ctx, RunLine run, ReadOpsState read = {},
                    onboarding::ListTemplates templates = {});

  /// Shows the first-launch sheet when it was never answered.
  void start();
  void sync();
  /// Opens the screen of a menu item's script; false when it is not one of these.
  bool choose(std::string_view script);
  /// The gate every network operation of the desktop is submitted to.
  [[nodiscard]] NetworkGate& network() noexcept { return gate_; }

 private:
  RunLine run_;
  ReadOpsState read_;
  NetworkGate gate_;
  PreviewWindow preview_;
  PrivacySettingsWindow privacy_;
  FirstLaunchSheet first_launch_;
  onboarding::NewProjectWizardWindow wizard_;
};

}  // namespace hefesto::shell::operations

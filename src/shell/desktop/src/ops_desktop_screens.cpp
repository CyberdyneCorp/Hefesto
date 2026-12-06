// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The m13-operations round-1 desktop screens (ops_desktop_screens.hpp).
// Owner: SHELL.

#include "ops_desktop_screens.hpp"

#include <string>
#include <utility>

#include "onboarding_menu.hpp"

namespace hefesto::shell::operations {

namespace {

OpsStartupState read_state(const ReadOpsState& read) { return read ? read() : OpsStartupState{}; }

}  // namespace

OpsDesktopScreens::OpsDesktopScreens(ScreenContext& ctx, RunLine run, ReadOpsState read,
                                     onboarding::ListTemplates templates)
    : run_(std::move(run)),
      read_(std::move(read)),
      gate_(read_state(read_).first_launch_answered, read_state(read_).privacy.choices),
      preview_(ctx, run_),
      privacy_(ctx, run_, [this] { return read_state(read_).privacy; }, preview_),
      first_launch_(
          ctx, run_, [this](const ConsentChoices& choices) { gate_.sheet_finished(choices); },
          [this] { preview_.open(PreviewCategory::crash_report); }),
      wizard_(ctx, run_, std::move(templates)) {}

void OpsDesktopScreens::start() {
  const OpsStartupState state = read_state(read_);
  first_launch_.show(FirstLaunchModel(state.first_launch_answered));
}

void OpsDesktopScreens::sync() {
  first_launch_.sync();
  privacy_.sync();
  preview_.sync();
  wizard_.sync();
}

bool OpsDesktopScreens::choose(std::string_view script) {
  if (script == onboarding::kNewProjectScript) {
    wizard_.open();
    return true;
  }
  if (script == kPrivacySettingsScript) {
    privacy_.open();
    return true;
  }
  return false;
}

}  // namespace hefesto::shell::operations

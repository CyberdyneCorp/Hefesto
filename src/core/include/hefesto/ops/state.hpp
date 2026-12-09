// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The app state folder of decision D-8 and the operations files in it
// (openspec/changes/m13-operations design D5, D6, D9; Q-TAPEOUT-130):
//   <state>/CrashReports/pending/<id>.raw|.json   crash records and reports
//   <state>/CrashReports/sent.log                 ids of sent reports (90 days)
//   <state>/ops/first-launch.json                 the Privacy and updates sheet
//   <state>/ops/update-state.json                 last accepted manifest per channel
//   <state>/preferences.json                      the user settings layer
//
// Owner: SCAFFOLD.

#pragma once

#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops {

/// HEFESTO_STATE_DIR when it is set and not empty (tests, portable
/// installs), else platform::default_storage_dir().
[[nodiscard]] platform::Path state_dir();

[[nodiscard]] platform::Path crash_reports_dir(const platform::Path& state);
[[nodiscard]] platform::Path crash_pending_dir(const platform::Path& state);
[[nodiscard]] platform::Path first_launch_file(const platform::Path& state);
[[nodiscard]] platform::Path update_state_file(const platform::Path& state);
[[nodiscard]] platform::Path preferences_file(const platform::Path& state);

}  // namespace hefesto::ops

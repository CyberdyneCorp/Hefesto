// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD.

#include "hefesto/ops/state.hpp"

#include <cstdlib>

#include "hefesto/platform/session_log.hpp"

namespace hefesto::ops {

platform::Path state_dir() {
  if (const char* dir = std::getenv("HEFESTO_STATE_DIR"); dir != nullptr && *dir != '\0') {
    return platform::Path{dir};
  }
  return platform::default_storage_dir();
}

platform::Path crash_reports_dir(const platform::Path& state) {
  return state / "CrashReports";
}

platform::Path crash_pending_dir(const platform::Path& state) {
  return crash_reports_dir(state) / "pending";
}

platform::Path first_launch_file(const platform::Path& state) {
  return state / "ops" / "first-launch.json";
}

platform::Path update_state_file(const platform::Path& state) {
  return state / "ops" / "update-state.json";
}

platform::Path preferences_file(const platform::Path& state) {
  return state / "preferences.json";
}

}  // namespace hefesto::ops

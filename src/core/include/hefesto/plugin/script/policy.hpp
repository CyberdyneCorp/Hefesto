// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sandbox policy of a script plugin's interpreter, derived from its
// grants (capability plugin-security-and-platforms, Requirements "Script
// plugin sandbox", "Permissions"; openspec/changes/m13-plugins design D19).
//
// The hefesto-scripting sandbox (hefesto/script/tcl/sandbox.hpp) removes
// `exec`, `socket`, `load`, `unload` and `exit`, refuses `open |...`, and
// limits every path to its roots. A plugin's roots are:
//
//   always                     its own install folder, read-only
//   files.read:plugin-data     `<app data>/plugin-data/<id>/`, read-only
//   files.write:plugin-data    the same folder, writable
//   files.read:user-picked     each file the user picked in this session,
//                              read-only
//   files.write:user-picked    the same files' folders are not granted; each
//                              picked file is writable
//   project.read               the project folder, read-only
//   project.write              the project folder read-only, and its
//                              `plugins/<id>/` data folder writable
//
// Reading stdin is refused (it would block outside the time limit), the
// `env` array is empty, and no source gate applies (the entry script is
// trusted by the plugin's own grant). The time limit is the evaluation
// limit of each top-level evaluation (one callback).
//
// Owner: SCRIPT (m13-plugins design D3).

#pragma once

#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/perm/permission.hpp"
#include "hefesto/script/tcl/sandbox.hpp"

namespace hefesto::plugin::script {

struct PolicyInputs {
  std::string id;
  platform::Path plugin_dir;     // <root>/<id>/<version>
  platform::Path app_data;       // empty: no plugin-data folder
  platform::Path project_root;   // empty: no project folder
  std::vector<platform::Path> user_picked;
  std::chrono::seconds time_limit{10};
};

/// `<app data>/plugin-data/<id>/` (plugin-packaging-and-distribution,
/// Requirement "Uninstall and disable").
[[nodiscard]] platform::Path plugin_data_dir(const platform::Path& app_data, std::string_view id);

/// The policy of the interpreter of a plugin granted `granted`.
[[nodiscard]] hefesto::script::SandboxPolicy make_policy(const perm::PermissionSet& granted, const PolicyInputs& in);

}  // namespace hefesto::plugin::script

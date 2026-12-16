// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sandbox policy of a script plugin (hefesto/plugin/script/policy.hpp).
// Owner: SCRIPT.

#include "hefesto/plugin/script/policy.hpp"

#include <utility>

namespace hefesto::plugin::script {

namespace {

using perm::Kind;

// Adds `paths` as writable roots when `write` is granted, else as
// read-only roots when `read` is.
void grant(hefesto::script::SandboxPolicy& policy, const perm::PermissionSet& granted, Kind read, Kind write,
           const std::vector<platform::Path>& paths) {
  if (granted.covers(write)) {
    policy.granted_roots.insert(policy.granted_roots.end(), paths.begin(), paths.end());
  } else if (granted.covers(read)) {
    policy.read_only_roots.insert(policy.read_only_roots.end(), paths.begin(), paths.end());
  }
}

void grant_project(hefesto::script::SandboxPolicy& policy, const perm::PermissionSet& granted,
                   const PolicyInputs& in) {
  if (in.project_root.empty()) {
    return;
  }
  if (granted.covers(Kind::project_read) || granted.covers(Kind::project_write)) {
    policy.read_only_roots.push_back(in.project_root);
  }
  if (granted.covers(Kind::project_write)) {
    policy.granted_roots.push_back(in.project_root / "plugins" / in.id);
  }
}

}  // namespace

platform::Path plugin_data_dir(const platform::Path& app_data, std::string_view id) {
  return app_data / "plugin-data" / std::string{id};
}

hefesto::script::SandboxPolicy make_policy(const perm::PermissionSet& granted, const PolicyInputs& in) {
  hefesto::script::SandboxPolicy policy;
  if (!in.plugin_dir.empty()) {
    policy.read_only_roots.push_back(in.plugin_dir);
  }
  if (!in.app_data.empty()) {
    grant(policy, granted, Kind::files_read_plugin_data, Kind::files_write_plugin_data,
          {plugin_data_dir(in.app_data, in.id)});
  }
  grant(policy, granted, Kind::files_read_user_picked, Kind::files_write_user_picked, in.user_picked);
  grant_project(policy, granted, in);
  policy.limits.time_limit = std::chrono::duration_cast<std::chrono::milliseconds>(in.time_limit);
  policy.environment.clear();
  policy.stdin_readable = false;
  policy.source_gate = nullptr;
  return policy;
}

}  // namespace hefesto::plugin::script

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `project new` (capability hefesto-onboarding-and-help "New-project
// command and atomic creation"; openspec/changes/m13-operations design
// D12, Q-TAPEOUT-147). Area contract; the PROJECT workstream implements it
// (round 1). The scaffold's create() answers OPS-NOTIMPL-001.
//
// Owner: PROJECT (skeleton by SCAFFOLD).

#pragma once

#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::ops::project {

struct NewProjectRequest {
  std::string template_id;
  std::string pdk;
  std::string pdk_version;  // empty: the installed version
  platform::Path folder;
  std::string units;  // empty: the template's
  bool magic_compat = true;
  std::string agent_provider = "none";
};

struct ProjectCreated {
  platform::Path folder;
  std::vector<platform::Path> files;
};

/// Creates the project atomically (temporary sibling folder, then rename).
[[nodiscard]] diag::Outcome<ProjectCreated> create(const NewProjectRequest& request);

}  // namespace hefesto::ops::project

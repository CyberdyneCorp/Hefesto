// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of `project new` (OPS-NOTIMPL-001 until PROJECT lands it).
//
// Owner: PROJECT (stub by SCAFFOLD).

#include "hefesto/ops/not_implemented.hpp"
#include "hefesto/ops/project/project.hpp"

namespace hefesto::ops::project {

diag::Outcome<ProjectCreated> create(const NewProjectRequest& /*request*/) {
  return not_implemented("project new");
}

}  // namespace hefesto::ops::project

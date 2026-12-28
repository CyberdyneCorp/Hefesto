// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of reliability/vis: CORE-NOTIMPL-017 until the workstream
// lands it.
//
// Owner: VIS (stubs by SCAFFOLD).

#include "hefesto/reliability/vis/vis.hpp"

#include "hefesto/reliability/not_implemented.hpp"

namespace hefesto::reliability {

diag::Outcome<std::vector<view3d::overlay::FieldSet>> datasets(const StoredRun& /*run*/) {
  return not_implemented("reliability overlay datasets");
}

}  // namespace hefesto::reliability

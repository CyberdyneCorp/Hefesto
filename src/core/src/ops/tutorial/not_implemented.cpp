// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of the tutorial contract (OPS-NOTIMPL-001 until round 3).
//
// Owner: TUTORIAL (stub by SCAFFOLD).

#include "hefesto/ops/not_implemented.hpp"
#include "hefesto/ops/tutorial/tutorial.hpp"

namespace hefesto::ops::tutorial {

diag::Outcome<Tutorial> read_tutorial(std::string_view /*text*/, const TutorialLimits& /*limits*/) {
  return not_implemented("tutorials");
}

}  // namespace hefesto::ops::tutorial

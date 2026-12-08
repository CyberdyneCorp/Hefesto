// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD (removed at the m13-operations exit with OPS-NOTIMPL-001).

#include "hefesto/ops/not_implemented.hpp"

#include <string>

namespace hefesto::ops {

diag::Diagnostic not_implemented(std::string_view what) {
  return diag::make(kNotImplemented, "not implemented yet: " + std::string{what});
}

}  // namespace hefesto::ops

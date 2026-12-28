// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD (removed at the change's exit with CORE-NOTIMPL-016).

#include "hefesto/collab/not_implemented.hpp"

#include <string>
#include <string_view>

#include "hefesto/diag/codes.hpp"

namespace hefesto::collab {

diag::Diagnostic not_implemented(std::string_view what) {
  return diag::make(diag::codes::kCollabNotImplemented, "not implemented yet: " + std::string{what});
}

}  // namespace hefesto::collab

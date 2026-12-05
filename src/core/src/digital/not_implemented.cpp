// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD (removed at the change's exit with CORE-NOTIMPL-012).

#include "hefesto/digital/not_implemented.hpp"

#include <string>

#include "hefesto/diag/codes.hpp"

namespace hefesto::digital {

diag::Diagnostic not_implemented(std::string_view what) {
  return diag::make(diag::codes::kDigitalNotImplemented, "not implemented yet: " + std::string{what});
}

}  // namespace hefesto::digital

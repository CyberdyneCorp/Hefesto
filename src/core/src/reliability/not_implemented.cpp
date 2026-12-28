// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD (removed at the change's exit with CORE-NOTIMPL-016).

#include "hefesto/reliability/not_implemented.hpp"

#include <string>

#include "hefesto/diag/codes.hpp"

namespace hefesto::reliability {

hefesto::diag::Diagnostic not_implemented(std::string_view what) {
  return hefesto::diag::make(hefesto::diag::codes::kReliabilityNotImplemented, "not implemented yet: " + std::string{what});
}

}  // namespace hefesto::reliability

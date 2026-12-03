// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD (removed at the M13 exit with CORE-NOTIMPL-011).

#include <string>

#include "hefesto/diag/codes.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"

namespace hefesto::tapeout::sealring {

diag::Diagnostic not_implemented(std::string_view what) {
  return diag::make(diag::codes::kTapeoutNotImplemented, "not implemented yet: " + std::string{what});
}

}  // namespace hefesto::tapeout::sealring

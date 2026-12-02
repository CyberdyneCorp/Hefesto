// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: the first tapeout SCAFFOLD to merge (m13-tapeout-signoff); removed
// at the M13 exit with CORE-NOTIMPL-011 by the last of the four tapeout
// changes.

#include "hefesto/tapeout/not_implemented.hpp"

#include <string>

#include "hefesto/diag/codes.hpp"

namespace hefesto::tapeout {

diag::Diagnostic not_implemented(std::string_view what) {
  return diag::make(diag::codes::kTapeoutNotImplemented, "not implemented yet: " + std::string{what});
}

}  // namespace hefesto::tapeout

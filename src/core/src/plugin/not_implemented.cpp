// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD (removed at the change's exit with CORE-NOTIMPL-014).

#include "hefesto/plugin/not_implemented.hpp"

#include <string>

#include "hefesto/diag/codes.hpp"

namespace hefesto::plugin {

hefesto::diag::Diagnostic not_implemented(std::string_view what) {
  return hefesto::diag::make(hefesto::diag::codes::kPluginNotImplemented, "not implemented yet: " + std::string{what});
}

}  // namespace hefesto::plugin

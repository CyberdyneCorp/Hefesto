// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub (openspec/changes/m13-tapeout-shuttle tasks.md 2.2): answers
// CORE-NOTIMPL-011 until PACKAGE lands it.
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/validate/validate.hpp"

#include "hefesto/tapeout/shuttle/not_implemented.hpp"

namespace hefesto::tapeout::shuttle {

ValidationReport validate_package(const ProgramProfile& /*profile*/, const std::filesystem::path& /*folder*/) {
  return ValidationReport{{not_implemented("shuttle::validate_package")}};
}

}  // namespace hefesto::tapeout::shuttle

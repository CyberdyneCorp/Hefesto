// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The CORE-NOTIMPL-011 helper and the scaffold stubs of the fill-level
// entry points of design D4 that no module owns yet: generate() answers
// TAPEOUT-FILLGEN-001 without a recipe and CORE-NOTIMPL-011 otherwise until
// the flows land (the dispatch on the recipe kind needs RECIPE's Recipe and
// moves here with SKYFILL); check() answers CORE-NOTIMPL-011 until RULES
// defines it in fill/density/ and removes it from this file (tasks.md 6.5).
//
// Owner: SCAFFOLD (removed at the M13 exit with CORE-NOTIMPL-011).

#include "hefesto/tapeout/fill/not_implemented.hpp"

#include <string>

#include "hefesto/diag/codes.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/fill.hpp"

namespace hefesto::tapeout::fill {

diag::Diagnostic not_implemented(std::string_view what) {
  return diag::make(diag::codes::kTapeoutNotImplemented, "not implemented yet: " + std::string{what});
}

diag::Outcome<FillResult> generate(const FillRequest& request) {
  if (request.recipe == nullptr) {
    return diag::make(codes::kNoRecipe, "no fill recipe for this layout");
  }
  return not_implemented("fill generation");
}

diag::Outcome<DensityReport> check(const DensityRequest& /*request*/) {
  return not_implemented("density check");
}

}  // namespace hefesto::tapeout::fill

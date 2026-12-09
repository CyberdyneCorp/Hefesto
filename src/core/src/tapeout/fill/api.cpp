// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// generate(): dispatch on the recipe kind (design D4). check() is in
// fill/density/check.cpp (RULES, tasks.md 6.5).
//
// Owner: SCAFFOLD.

#include "hefesto/tapeout/fill/api.hpp"

#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/native/native.hpp"
#include "hefesto/tapeout/fill/not_implemented.hpp"
#include "hefesto/tapeout/fill/paint/painted.hpp"
#include "hefesto/tapeout/fill/sky130/tiled.hpp"

namespace hefesto::tapeout::fill {

diag::Outcome<FillResult> generate(const FillRequest& request) {
  if (request.recipe == nullptr) {
    return diag::make(codes::kNoRecipe, "no fill recipe for this layout");
  }
  switch (request.recipe->kind) {
    case RecipeKind::magic_tiled_style:
      return generate_tiled(request);
    case RecipeKind::magic_paint_style:
      return generate_painted(request);
    case RecipeKind::native:
      return generate_native(request);
  }
  return not_implemented("fill recipe kind");
}

}  // namespace hefesto::tapeout::fill

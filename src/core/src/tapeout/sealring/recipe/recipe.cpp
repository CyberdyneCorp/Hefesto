// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The seal ring recipe registry ("Seal ring recipe registry", design D4)
// and the program-profile seam (design D11).
// Owner: RECIPE.

#include "hefesto/tapeout/sealring/recipe/recipe.hpp"

#include <array>
#include <string>

#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/diag_codes.hpp"

namespace hefesto::tapeout::sealring {

namespace {

// sky130: the open_pdks generator's 6 µm band outside the chip area.
Recipe sky130_recipe(std::string_view name) {
  return Recipe{std::string{name}, Kind::sky130_quadrant, 6000, "", 5, "advSeal_6um_gen"};
}

// ihp-sg13g2: the side cell's band, FIXED_BBOX y -1440..700 internal units
// of 5 nm (10.7 µm); the separation to the padframe is added by the assembly.
// The default ring is IHP's PCell, cell `sealring` (task 6.4, Q-TAPEOUT-13
// Verified); `-magic` gives the assembly `sealring_complete`.
Recipe ihp_recipe() {
  return Recipe{"ihp-sg13g2", Kind::ihp_side_corner, 10700, "", 5, "sealring"};
}

// gf180mcu: 26 µm (wafer.space). The reference script's default width and
// top cell name are recorded by golden task 2.1 (Q-TAPEOUT-37); until then
// the wafer.space width and the spec's name are used.
Recipe gf180_recipe(std::string_view name) {
  return Recipe{std::string{name}, Kind::native_gf180, 26000, "GUARD_RING_MK", 5, "sealring"};
}

constexpr std::array<std::string_view, 4> kGf180 = {"gf180mcuA", "gf180mcuB", "gf180mcuC", "gf180mcuD"};

}  // namespace

std::string_view kind_name(Kind kind) noexcept {
  switch (kind) {
    case Kind::sky130_quadrant:
      return "sky130-quadrant";
    case Kind::ihp_side_corner:
      return "ihp-side-corner";
    case Kind::native_gf180:
      return "native";
  }
  return "native";
}

diag::Diagnostic cancelled() {
  return diag::make(ui::codes::kInterrupted, "[Interrupted]");
}

std::vector<Recipe> recipes_for_name(std::string_view technology_name) {
  if (technology_name == "sky130A" || technology_name == "sky130B") {
    return {sky130_recipe(technology_name)};
  }
  if (technology_name == "ihp-sg13g2") {
    return {ihp_recipe()};
  }
  for (const std::string_view gf : kGf180) {
    if (technology_name == gf) {
      return {gf180_recipe(gf)};
    }
  }
  return {};
}

std::vector<Recipe> recipes_for(const tech::Technology& technology) {
  return recipes_for_name(technology.name());
}

diag::Outcome<Recipe> find_recipe(const std::vector<Recipe>& recipes, std::string_view name,
                                  std::string_view technology_name) {
  std::string names;
  for (const Recipe& recipe : recipes) {
    if (recipe.name == name) {
      return recipe;
    }
    names += (names.empty() ? "" : " ") + recipe.name;
  }
  return diag::make(codes::kUnknownRecipe, "unknown seal ring recipe \"" + std::string{name} +
                                               "\" for technology \"" + std::string{technology_name} +
                                               "\"; recipes: " + (names.empty() ? "(none)" : names));
}

ProgramSealPolicy program_seal_policy(const editor::EditorState& /*editor*/) {
  // m13-tapeout-shuttle's program profile (profile.hpp) is not on main yet:
  // no profile supplies a ring (design D11; RECIPE task 4.3 switches over).
  return ProgramSealPolicy{};
}

diag::Status check_program_policy(const ProgramSealPolicy& policy) {
  if (!policy.supplied_by_program) {
    return diag::Done{};
  }
  return diag::make(codes::kProgramRing,
                    "the " + policy.program + " program supplies its own seal ring; none is generated");
}

}  // namespace hefesto::tapeout::sealring

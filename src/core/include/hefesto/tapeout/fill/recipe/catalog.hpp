// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading and looking up fill recipes and density rule sets (capability
// tapeout-fill-and-density "Fill recipe and rule-set data", "Fill recipe
// registry"; Q-TAPEOUT-45; design D4 and "Area contracts" RECIPE).
//
// Lookup order, first definition of an id wins:
//   1. the project file named by the setting tapeout.fill.recipes
//   2. the PDK pack's libs.tech/hefesto/fill.json, when present
//   3. the bundled file assets/tapeout/fill/<family>.json (embedded)
// A file that fails validation is rejected whole (TAPEOUT-FILLGEN-002 or
// TAPEOUT-DENSITY-002, recorded in RecipeCatalog::rejected) and lookup goes
// on; a file at an input limit stops the load (TAPEOUT-FILLGEN-003 or
// TAPEOUT-DENSITY-007).
//
// Owner: RECIPE.

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/recipe/limits.hpp"
#include "hefesto/tapeout/fill/recipe/recipe.hpp"

namespace hefesto::platform {
class FileSystem;
}

namespace hefesto::tapeout::fill {

/// The data file schema this build reads.
inline constexpr int kRecipeSchema = 1;

/// The PDK pack file, relative to the PDK variant root.
inline constexpr std::string_view kPdkPackFile = "libs.tech/hefesto/fill.json";

struct CatalogSources {
  platform::FileSystem* fs = nullptr;                    // required for the project and pack files
  std::string pdk_variant;                               // sky130A, gf180mcuD, ihp-sg13g2, ...
  std::optional<std::filesystem::path> project_file;     // tapeout.fill.recipes, resolved
  std::optional<std::filesystem::path> pdk_root;         // the PDK variant root
};

struct RecipeCatalog {
  std::vector<Recipe> recipes;       // first definition of each id, lookup order
  std::vector<RuleSet> rule_sets;
  std::vector<diag::Diagnostic> rejected;  // files rejected on the way (warnings to show)
};

/// The bundled family of a PDK variant: "sky130" (sky130A/B), "gf180mcu"
/// (gf180mcuA..D), "ihp" (ihp-sg13g2, ihp-sg13cmos5l); empty if unknown.
[[nodiscard]] std::string family_of(std::string_view pdk_variant);

/// The bundled data file of a family (embedded at build time), if any.
[[nodiscard]] std::optional<std::string_view> bundled_file(std::string_view family) noexcept;

/// Parses one data file. `origin` names it in diagnostics and is recorded on
/// each recipe and rule set.
[[nodiscard]] diag::Outcome<CatalogFile> parse_catalog_json(std::string_view text, std::string_view origin,
                                                            const Limits& limits);

/// The catalog of `sources.pdk_variant` (lookup order above).
/// TAPEOUT-FILLGEN-001 when no file serves the variant's family.
[[nodiscard]] diag::Outcome<RecipeCatalog> load_catalog(const CatalogSources& sources, const Limits& limits);

/// The default recipe of `pdk_variant`: the first recipe serving it with
/// is_default, else the first serving it; nullptr if none.
[[nodiscard]] const Recipe* default_recipe(const RecipeCatalog& catalog, std::string_view pdk_variant);
[[nodiscard]] const Recipe* find_recipe(const RecipeCatalog& catalog, std::string_view id);
[[nodiscard]] const RuleSet* find_rule_set(const RecipeCatalog& catalog, std::string_view id);
/// The default rule set of `pdk_variant` (as default_recipe).
[[nodiscard]] const RuleSet* default_rule_set(const RecipeCatalog& catalog, std::string_view pdk_variant);

}  // namespace hefesto::tapeout::fill

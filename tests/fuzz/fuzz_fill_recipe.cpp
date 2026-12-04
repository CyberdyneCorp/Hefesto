// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for fill recipe data files (capability
// tapeout-fill-and-density "Fill recipe and rule-set data", "Fill and
// density input limits"; openspec/changes/m13-tapeout-fill design D17,
// tasks.md 3.3). The input is a recipe file: it is parsed with the default
// limits and looked up as a project file in front of the bundled sky130
// file. Checks: no crash, deterministic results, every accepted recipe
// within the limits of Q-TAPEOUT-46, and the lookup always defines
// sky130-fill (a default recipe for sky130A may legitimately be absent).
//
// Owner: RECIPE.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace {

namespace fill = hefesto::tapeout::fill;

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

void check_recipe(const fill::Recipe& recipe, const fill::Limits& limits) {
  require(!recipe.id.empty() && !recipe.pdks.empty() && !recipe.layers.empty());
  require(recipe.layers.size() <= limits.max_layers);
  require(recipe.x28_map.size() <= limits.max_layers);
  if (recipe.kind == fill::RecipeKind::magic_tiled_style) {
    require(recipe.tile > 0 && recipe.halo >= 0 && recipe.halo * 2 <= recipe.tile);
  } else {
    require(recipe.halo == 0);
  }
  for (const fill::Nm size : {recipe.tile, recipe.window, recipe.step}) {
    require(size == 0 || (size >= limits.min_size && size <= limits.max_size));
  }
  for (const fill::FillLayer& layer : recipe.layers) {
    require(!layer.target || (*layer.target >= 0.0 && *layer.target <= 1.0));
    require(!layer.lattice || layer.lattice->pitch >= layer.lattice->cell);
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::string text{hefesto::fuzz::as_text(data, size)};
  const fill::Limits limits;
  const auto first = fill::parse_catalog_json(text, "fuzz.json", limits);
  const auto second = fill::parse_catalog_json(text, "fuzz.json", limits);
  require(first.ok() == second.ok());
  if (!first.ok()) {
    require(first.error() == second.error());
  } else {
    require(first.value().recipes.size() <= limits.max_recipes);
    for (const fill::Recipe& recipe : first.value().recipes) {
      check_recipe(recipe, limits);
    }
  }

  hefesto::platform::MemoryFileSystem fs;
  if (!fs.write_atomic("/p/fill.json", text).ok()) {
    return 0;
  }
  fill::CatalogSources sources;
  sources.fs = &fs;
  sources.pdk_variant = "sky130A";
  sources.project_file = "/p/fill.json";
  const auto catalog = fill::load_catalog(sources, limits);
  if (catalog.ok()) {
    // The id is always defined (project or bundled), but a project file may
    // redefine every sky130 recipe for other PDKs: no default recipe is then
    // a valid state (TAPEOUT-FILLGEN-001 at run time), not a crash.
    require(fill::find_recipe(catalog.value(), "sky130-fill") != nullptr);
    if (const fill::Recipe* recipe = fill::default_recipe(catalog.value(), "sky130A")) {
      require(std::find(recipe->pdks.begin(), recipe->pdks.end(), "sky130A") != recipe->pdks.end());
    }
  }
  return 0;
}

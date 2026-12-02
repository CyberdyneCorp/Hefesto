// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the recipe catalog (tasks.md 2.2); RECIPE replaces them
// (tasks.md 3.1).
//
// Owner: RECIPE.

#include "hefesto/tapeout/fill/recipe/catalog.hpp"

#include "hefesto/tapeout/fill/not_implemented.hpp"

namespace hefesto::tapeout::fill {

std::string family_of(std::string_view /*pdk_variant*/) {
  return {};
}

std::optional<std::string_view> bundled_file(std::string_view /*family*/) noexcept {
  return std::nullopt;
}

diag::Outcome<CatalogFile> parse_catalog_json(std::string_view /*text*/, std::string_view /*origin*/,
                                              const Limits& /*limits*/) {
  return not_implemented("fill recipe files");
}

diag::Outcome<RecipeCatalog> load_catalog(const CatalogSources& /*sources*/, const Limits& /*limits*/) {
  return not_implemented("fill recipe lookup");
}

const Recipe* default_recipe(const RecipeCatalog& /*catalog*/, std::string_view /*pdk_variant*/) {
  return nullptr;
}

const Recipe* find_recipe(const RecipeCatalog& /*catalog*/, std::string_view /*id*/) {
  return nullptr;
}

const RuleSet* find_rule_set(const RecipeCatalog& /*catalog*/, std::string_view /*id*/) {
  return nullptr;
}

const RuleSet* default_rule_set(const RecipeCatalog& /*catalog*/, std::string_view /*pdk_variant*/) {
  return nullptr;
}

}  // namespace hefesto::tapeout::fill

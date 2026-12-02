// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Recipe and rule-set lookup (capability tapeout-fill-and-density "Fill
// recipe and rule-set data", "Fill recipe registry"; Q-TAPEOUT-45): the
// project file, then the PDK pack's libs.tech/hefesto/fill.json, then the
// bundled file; the first file that defines an id wins for that id. A
// rejected file contributes nothing; a file at an input limit stops the
// load (Q-TAPEOUT-46).
//
// Owner: RECIPE.

#include "hefesto/tapeout/fill/recipe/catalog.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/fill/codes.hpp"

namespace hefesto::tapeout::fill {

namespace {

bool is_limit(const diag::Diagnostic& diagnostic) {
  return diagnostic.code == codes::kFillLimit || diagnostic.code == codes::kDensityLimit;
}

bool serves(const std::vector<std::string>& pdks, std::string_view pdk_variant) {
  return std::find(pdks.begin(), pdks.end(), pdk_variant) != pdks.end();
}

template <typename T>
bool has_id(const std::vector<T>& items, std::string_view id) {
  return std::any_of(items.begin(), items.end(), [&](const T& item) { return item.id == id; });
}

template <typename T>
void merge_new(std::vector<T>& into, std::vector<T>&& from) {
  for (T& item : from) {
    if (!has_id(into, item.id)) {
      into.push_back(std::move(item));
    }
  }
}

template <typename T>
const T* find_id(const std::vector<T>& items, std::string_view id) {
  const auto it = std::find_if(items.begin(), items.end(), [&](const T& item) { return item.id == id; });
  return it == items.end() ? nullptr : &*it;
}

// The first item serving `pdk_variant` with is_default, else the first serving it.
template <typename T>
const T* default_for(const std::vector<T>& items, std::string_view pdk_variant) {
  const T* first = nullptr;
  for (const T& item : items) {
    if (!serves(item.pdks, pdk_variant)) {
      continue;
    }
    if (item.is_default) {
      return &item;
    }
    first = first == nullptr ? &item : first;
  }
  return first;
}

// One file of the lookup: its text, or a diagnostic. `optional` files that
// do not exist are skipped (nullopt).
std::optional<diag::Outcome<std::string>> read_source(platform::FileSystem& fs, const std::filesystem::path& path,
                                                      bool optional, const Limits& limits) {
  if (optional && !fs.exists(path)) {
    return std::nullopt;
  }
  auto text = fs.read_at_most(path, limits.max_file_bytes + 1);
  if (text.ok() && text.value().size() > limits.max_file_bytes) {
    return diag::Outcome<std::string>{diag::make(
        codes::kFillLimit, "fill recipe file '" + path.string() + "': data file size exceeds the limit of " +
                               std::to_string(limits.max_file_bytes) + " bytes",
        diag::SourceLocation{path.string(), 0})};
  }
  return text;
}

// Adds one file's text to the catalog; false (with `stop` set) when the file
// is at an input limit, which ends the lookup.
bool add_text(RecipeCatalog& catalog, std::string_view text, std::string_view origin, const Limits& limits,
              std::optional<diag::Diagnostic>& stop) {
  auto file = parse_catalog_json(text, origin, limits);
  if (!file.ok()) {
    if (is_limit(file.error())) {
      stop = file.error();
      return false;
    }
    catalog.rejected.push_back(file.error());
    return true;
  }
  merge_new(catalog.recipes, std::move(file.value().recipes));
  merge_new(catalog.rule_sets, std::move(file.value().rule_sets));
  return true;
}

// Adds a project or pack file; a read failure of a named file is recorded.
bool add_path(RecipeCatalog& catalog, const CatalogSources& sources, const std::filesystem::path& path,
              bool optional, const Limits& limits, std::optional<diag::Diagnostic>& stop) {
  if (sources.fs == nullptr) {
    return true;
  }
  auto text = read_source(*sources.fs, path, optional, limits);
  if (!text) {
    return true;
  }
  if (!text->ok()) {
    if (is_limit(text->error())) {
      stop = text->error();
      return false;
    }
    catalog.rejected.push_back(text->error());
    return true;
  }
  return add_text(catalog, text->value(), path.string(), limits, stop);
}

}  // namespace

std::string family_of(std::string_view pdk_variant) {
  if (pdk_variant.starts_with("sky130")) {
    return "sky130";
  }
  if (pdk_variant.starts_with("gf180mcu")) {
    return "gf180mcu";
  }
  if (pdk_variant.starts_with("ihp-sg13")) {
    return "ihp";
  }
  return {};
}

diag::Outcome<RecipeCatalog> load_catalog(const CatalogSources& sources, const Limits& limits) {
  const std::string family = family_of(sources.pdk_variant);
  const auto bundled = bundled_file(family);
  if (!bundled) {
    return diag::make(codes::kNoRecipe, "no fill recipe data for PDK '" + sources.pdk_variant + "'");
  }
  RecipeCatalog catalog;
  std::optional<diag::Diagnostic> stop;
  bool go_on = !sources.project_file || add_path(catalog, sources, *sources.project_file, false, limits, stop);
  if (go_on && sources.pdk_root) {
    go_on = add_path(catalog, sources, *sources.pdk_root / std::string{kPdkPackFile}, true, limits, stop);
  }
  if (go_on) {
    go_on = add_text(catalog, *bundled, "bundled:assets/tapeout/fill/" + family + ".json", limits, stop);
  }
  if (!go_on) {
    return *stop;
  }
  return catalog;
}

const Recipe* default_recipe(const RecipeCatalog& catalog, std::string_view pdk_variant) {
  return default_for(catalog.recipes, pdk_variant);
}

const Recipe* find_recipe(const RecipeCatalog& catalog, std::string_view id) {
  return find_id(catalog.recipes, id);
}

const RuleSet* find_rule_set(const RecipeCatalog& catalog, std::string_view id) {
  return find_id(catalog.rule_sets, id);
}

const RuleSet* default_rule_set(const RecipeCatalog& catalog, std::string_view pdk_variant) {
  return default_for(catalog.rule_sets, pdk_variant);
}

}  // namespace hefesto::tapeout::fill

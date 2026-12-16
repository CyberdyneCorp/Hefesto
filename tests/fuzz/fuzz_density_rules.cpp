// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for density rule-set data files (capability
// tapeout-fill-and-density "Fill recipe and rule-set data", "Density rule
// sets", "Fill and density input limits"; openspec/changes/m13-tapeout-fill
// design D17, tasks.md 3.3). The input is a rule-set file. Checks: no
// crash, deterministic results, every accepted rule within the limits of
// Q-TAPEOUT-46 with consistent bounds, and the window cap check of every
// window rule on a 100 mm die (it must answer, never overflow).
//
// Owner: RECIPE.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace {

namespace fill = hefesto::tapeout::fill;

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

void check_rule(const fill::DensityRule& rule, const fill::Limits& limits) {
  require(!rule.id.empty() && !rule.layer.empty() && !rule.source.file.empty());
  require(!rule.min || !rule.max || *rule.min <= *rule.max);
  if (rule.scope != fill::RuleScope::window) {  // global and region rules (Q-TAPEOUT-235) take no window
    require(rule.window == 0 && rule.step == 0);
    return;
  }
  require(rule.window >= limits.min_size && rule.window <= limits.max_size);
  require(rule.step >= limits.min_size && rule.step <= limits.max_size);
  const auto status = fill::check_rule_windows(rule.id, limits.max_size, limits.max_size, rule.window, rule.step, limits);
  require(status.ok() == (fill::window_count(limits.max_size, limits.max_size, rule.window, rule.step) <=
                          limits.max_windows_per_rule));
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
    return 0;
  }
  std::size_t rules = 0;
  for (const fill::RuleSet& set : first.value().rule_sets) {
    require(!set.id.empty() && !set.pdks.empty());
    rules += set.rules.size();
    for (const fill::DensityRule& rule : set.rules) {
      check_rule(rule, limits);
    }
  }
  require(rules <= limits.max_rules);
  return 0;
}

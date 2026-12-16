// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Task 4.5: the gf180mcu density deck's rules, as TAPEOUT-FILL-DEN-10
// captured them (tests/golden/TAPEOUT/cases/TAPEOUT-FILL-DEN-10/expected/
// rules.json), are in the bundled rule set gf180mcu-precheck with the same
// id, scope and bounds, each with a trace (Q-TAPEOUT-7, Q-TAPEOUT-77,
// Q-TAPEOUT-135).
//
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace fill = hefesto::tapeout::fill;

namespace {

constexpr const char* kRules = "[cap:tapeout-fill-and-density][req:Density rule sets]";

std::optional<double> bound(const nlohmann::json& rule, const char* key) {
  const auto it = rule.find(key);
  if (it == rule.end() || it->is_null()) {
    return std::nullopt;
  }
  return it->get<double>();
}

fill::RuleScope scope_of(const std::string& text) {
  if (text == "window") {
    return fill::RuleScope::window;
  }
  return text == "region" ? fill::RuleScope::region : fill::RuleScope::global;
}

}  // namespace

TEST_CASE("the gf180mcu rule set holds every rule of TAPEOUT-FILL-DEN-10", kRules) {
  std::ifstream in(std::string{HEFESTO_SOURCE_DIR} +
                   "/tests/golden/TAPEOUT/cases/TAPEOUT-FILL-DEN-10/expected/rules.json");
  REQUIRE(in.good());
  std::stringstream text;
  text << in.rdbuf();
  const nlohmann::json captured = nlohmann::json::parse(text.str());

  const auto data = fill::bundled_file("gf180mcu");
  REQUIRE(data.has_value());
  const auto file = fill::parse_catalog_json(*data, "gf180mcu", fill::Limits{});
  REQUIRE(file.ok());
  const auto set = std::find_if(file.value().rule_sets.begin(), file.value().rule_sets.end(),
                                [](const auto& rs) { return rs.id == "gf180mcu-precheck"; });
  REQUIRE(set != file.value().rule_sets.end());

  REQUIRE(captured.at("rules").size() == 10);
  for (const auto& deck_rule : captured.at("rules")) {
    const std::string id = deck_rule.at("id").get<std::string>();
    INFO(id);
    const auto it = std::find_if(set->rules.begin(), set->rules.end(), [&](const auto& r) { return r.id == id; });
    REQUIRE(it != set->rules.end());
    CHECK(it->scope == scope_of(deck_rule.at("scope").get<std::string>()));
    CHECK(it->min == bound(deck_rule, "min"));
    CHECK(it->max == bound(deck_rule, "max"));
    CHECK(it->source.ref.find("6290c634") != std::string::npos);
    CHECK_FALSE(it->source.rule.empty());
    // A region rule bounds nothing, so it never blocks (Q-TAPEOUT-135).
    CHECK(it->blocking == (it->scope != fill::RuleScope::region));
  }
}

TEST_CASE("a region rule takes no window or step", "[cap:tapeout-fill-and-density][req:Fill recipe and rule-set data]") {
  const std::string text = R"({"schema": 1, "family": "gf180mcu", "rule_sets": [{"id": "x", "pdks": ["gf180mcuD"],
    "kind": "native", "rules": [{"id": "DCF.1a", "layer": "22/0", "scope": "region", "window_um": 10,
    "source": {"file": "f", "ref": "r", "rule": "DCF.1a"}}]}]})";
  const auto file = fill::parse_catalog_json(text, "project.json", fill::Limits{});
  REQUIRE_FALSE(file.ok());
  CHECK(file.error().code == "TAPEOUT-DENSITY-002");
  CHECK(file.error().text.find("/rule_sets/0/rules/0") != std::string::npos);
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Dependency resolution and load order (m13-plugins task 6.2): "Highest
// compatible version" (PLUGIN-DEP-01), "Conflict" (PLUGIN-DEP-02), the
// cycle, the 10 000-step cap at and one past it, and the load order.
// Owner: LOADER.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/plugin/registry/codes.hpp"
#include "hefesto/plugin/registry/resolve.hpp"

using namespace hefesto;
using namespace hefesto::plugin;
using namespace hefesto::plugin::registry;

namespace {

constexpr const char* kTags = "[cap:plugin-packaging-and-distribution][req:Dependency and version compatibility]";
constexpr const char* kLimitTags = "[cap:plugin-packaging-and-distribution][req:Dependency and version compatibility]"
                                   "[limit]";

manifest::Dependency dep(std::string id, std::string range) {
  return {std::move(id), range, *manifest::Range::parse(range)};
}

Candidate cand(std::string id, std::string_view version, std::vector<manifest::Dependency> deps = {}) {
  return {std::move(id), *manifest::SemVer::parse(version), std::move(deps)};
}

Request req(std::string id, std::string range = "*") {
  return {std::move(id), *manifest::Range::parse(range), range};
}

}  // namespace

TEST_CASE("Highest compatible version", kTags) {
  const std::vector<Candidate> installed = {
      cand("org.example.geomkit", "2.0.0"),
      cand("org.example.geomkit", "2.3.1"),
      cand("org.example.geomkit", "3.0.0"),
      cand("org.example.a", "1.0.0", {dep("org.example.geomkit", "^2.0.0")}),
      cand("org.example.b", "1.0.0", {dep("org.example.geomkit", ">=2.1.0 <3.0.0")}),
  };
  const std::vector<Request> enabled = {req("org.example.a"), req("org.example.b")};
  const auto plan = resolve(installed, enabled);
  REQUIRE(plan.ok());
  CHECK(plan.value().chosen.at("org.example.geomkit").to_string() == "2.3.1");
  CHECK(plan.value().order == std::vector<std::string>{"org.example.geomkit", "org.example.a", "org.example.b"});
}

TEST_CASE("Conflict", kTags) {
  const std::vector<Candidate> installed = {
      cand("org.example.geomkit", "2.4.0"),
      cand("org.example.geomkit", "3.1.0"),
      cand("org.example.a", "1.0.0", {dep("org.example.geomkit", "^2.0.0")}),
      cand("org.example.b", "1.0.0", {dep("org.example.geomkit", "^3.0.0")}),
  };
  const auto plan = resolve(installed, std::vector<Request>{req("org.example.a"), req("org.example.b")});
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == codes::kDepConflict);
  CHECK(plan.error().text.find("^2.0.0 by org.example.a@1.0.0") != std::string::npos);
  CHECK(plan.error().text.find("^3.0.0 by org.example.b@1.0.0") != std::string::npos);
  // A alone still resolves: refusing B changes nothing for A.
  CHECK(resolve(installed, std::vector<Request>{req("org.example.a")}).ok());
}

TEST_CASE("a missing dependency is named with its requirer", kTags) {
  const std::vector<Candidate> installed = {cand("org.example.a", "1.0.0", {dep("org.example.geomkit", "^2.0.0")})};
  const auto plan = resolve(installed, std::vector<Request>{req("org.example.a")});
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == codes::kDepConflict);
  CHECK(plan.error().text.find("org.example.geomkit is not installed") != std::string::npos);
}

TEST_CASE("backtracking takes a lower version of a dependent", kTags) {
  // a 2.0.0 needs geomkit ^3 (absent); a 1.0.0 needs ^2: a 1.0.0 is chosen.
  const std::vector<Candidate> installed = {
      cand("org.example.geomkit", "2.0.0"),
      cand("org.example.a", "2.0.0", {dep("org.example.geomkit", "^3.0.0")}),
      cand("org.example.a", "1.0.0", {dep("org.example.geomkit", "^2.0.0")}),
  };
  const auto plan = resolve(installed, std::vector<Request>{req("org.example.a")});
  REQUIRE(plan.ok());
  CHECK(plan.value().chosen.at("org.example.a").to_string() == "1.0.0");
}

TEST_CASE("a requested range restricts the version (--plugin id@range)", kTags) {
  const std::vector<Candidate> installed = {cand("org.example.a", "1.0.0"), cand("org.example.a", "2.0.0")};
  const auto plan = resolve(installed, std::vector<Request>{req("org.example.a", "^1.0.0")});
  REQUIRE(plan.ok());
  CHECK(plan.value().chosen.at("org.example.a").to_string() == "1.0.0");
}

TEST_CASE("a cycle is refused with PLUGIN-DEP-003 listing it from the smallest id", kTags) {
  const std::vector<Candidate> installed = {
      cand("org.example.c", "1.0.0", {dep("org.example.b", "*")}),
      cand("org.example.b", "1.0.0", {dep("org.example.d", "*")}),
      cand("org.example.d", "1.0.0", {dep("org.example.c", "*")}),
  };
  const auto plan = resolve(installed, std::vector<Request>{req("org.example.c")});
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == codes::kDepCycle);
  CHECK(plan.error().text == "dependency cycle: org.example.b -> org.example.d -> org.example.c -> org.example.b");
}

TEST_CASE("load order is topological with ties broken by id", kTags) {
  const std::vector<Candidate> installed = {
      cand("org.z.top", "1.0.0", {dep("org.m.mid", "*"), dep("org.a.leaf", "*")}),
      cand("org.m.mid", "1.0.0", {dep("org.b.leaf", "*")}),
      cand("org.a.leaf", "1.0.0"),
      cand("org.b.leaf", "1.0.0"),
      cand("org.c.alone", "1.0.0"),
  };
  const auto plan = resolve(installed, std::vector<Request>{req("org.z.top"), req("org.c.alone")});
  REQUIRE(plan.ok());
  CHECK(plan.value().order ==
        std::vector<std::string>{"org.a.leaf", "org.b.leaf", "org.c.alone", "org.m.mid", "org.z.top"});
}

TEST_CASE("the search stops at 10 000 steps, at and one past the cap, in both modes", kLimitTags) {
  // r needs a; every version of a but the lowest needs an absent plugin, so
  // the search tries r (1 step) and then each version of a (1 step each).
  auto problem = [](std::size_t versions) {
    std::vector<Candidate> c{cand("org.example.r", "1.0.0", {dep("org.example.a", "*")})};
    for (std::size_t v = 0; v < versions; ++v) {
      std::vector<manifest::Dependency> deps;
      if (v > 0) {
        deps.push_back(dep("org.example.absent", "*"));
      }
      c.push_back(cand("org.example.a", "1.0." + std::to_string(v), std::move(deps)));
    }
    return c;
  };
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);  // resolution has no compat setting
    const auto at = resolve(problem(9999), std::vector<Request>{req("org.example.r")});
    REQUIRE(at.ok());
    CHECK(at.value().steps == 10000);
    CHECK(at.value().chosen.at("org.example.a").to_string() == "1.0.0");
    const auto past = resolve(problem(10000), std::vector<Request>{req("org.example.r")});
    REQUIRE_FALSE(past.ok());
    CHECK(past.error().code == codes::kDepSearchCap);
  }
}

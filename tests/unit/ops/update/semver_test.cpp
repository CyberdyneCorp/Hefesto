// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SemVer 2.0 parsing and precedence for update manifests (capability
// hefesto-product-operations "Update manifest and verification";
// openspec/changes/m13-operations tasks.md 8.2; Q-TAPEOUT-136).
//
// Owner: UPDATE.

#include <catch2/catch_test_macros.hpp>

#include <string_view>
#include <vector>

#include "hefesto/ops/update/semver.hpp"

namespace update = hefesto::ops::update;

#define UPDATE_TAGS "[cap:hefesto-product-operations][req:Update manifest and verification]"

namespace {

int order(std::string_view a, std::string_view b) {
  const auto x = update::parse_semver(a);
  const auto y = update::parse_semver(b);
  REQUIRE(x.has_value());
  REQUIRE(y.has_value());
  return update::compare(*x, *y);
}

}  // namespace

TEST_CASE("SemVer 2.0 versions parse; malformed ones do not", UPDATE_TAGS) {
  for (const std::string_view good : {"0.0.1", "1.2.0", "10.20.30", "1.3.0-beta.2", "1.0.0-alpha+001",
                                      "1.0.0+20130313144700", "1.0.0-x-y-z.--"}) {
    INFO(good);
    CHECK(update::parse_semver(good).has_value());
  }
  for (const std::string_view bad : {"", "1", "1.2", "1.2.3.4", "01.2.3", "1.02.3", "1.2.3-", "1.2.3-01",
                                     "1.2.3-beta..1", "1.2.3+", "v1.2.3", "1.2.3 ", "-1.2.3"}) {
    INFO(bad);
    CHECK_FALSE(update::parse_semver(bad).has_value());
  }
}

TEST_CASE("SemVer precedence follows section 11 of the specification", UPDATE_TAGS) {
  const std::vector<std::string_view> ascending = {"1.0.0-alpha",      "1.0.0-alpha.1", "1.0.0-alpha.beta",
                                                   "1.0.0-beta",       "1.0.0-beta.2",  "1.0.0-beta.11",
                                                   "1.0.0-rc.1",       "1.0.0",         "1.2.0",
                                                   "1.3.0-beta.2",     "1.3.0",         "2.0.0"};
  for (std::size_t i = 0; i + 1 < ascending.size(); ++i) {
    INFO(ascending[i] << " < " << ascending[i + 1]);
    CHECK(order(ascending[i], ascending[i + 1]) < 0);
    CHECK(order(ascending[i + 1], ascending[i]) > 0);
  }
  CHECK(order("1.0.0+a", "1.0.0+b") == 0);  // build metadata is ignored
}

TEST_CASE("dotted OS versions compare numerically", UPDATE_TAGS) {
  CHECK(update::compare_dotted("14.5", "14.0") == 1);
  CHECK(update::compare_dotted("14", "14.0") == 0);
  CHECK(update::compare_dotted("2.28", "2.31") == -1);
  CHECK(update::compare_dotted("10.0", "9.9") == 1);
  CHECK_FALSE(update::compare_dotted("14.x", "14").has_value());
  CHECK_FALSE(update::compare_dotted("", "14").has_value());
  // Regression (review of PR #189, finding 13): a part past 64 bits read as 0,
  // so "99999999999999999999" compared equal to "0".
  CHECK_FALSE(update::compare_dotted("99999999999999999999", "0").has_value());
  CHECK_FALSE(update::compare_dotted("14", "14.99999999999999999999").has_value());
}

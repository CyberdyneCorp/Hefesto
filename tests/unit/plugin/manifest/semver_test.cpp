// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SemVer 2.0.0 and the npm range subset of plugin manifests (m13-plugins
// task 5.2). Owner: MANIFEST.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

#include "hefesto/plugin/manifest/semver.hpp"

using namespace hefesto::plugin::manifest;

namespace {

constexpr const char* kTags = "[cap:plugin-packaging-and-distribution][req:Manifest format]";

struct RangeCase {
  std::string_view range;
  std::string_view version;
  bool expected;
};

// npm subset semantics, pre-release edges included (>= 60 rows).
constexpr RangeCase kRangeCases[] = {
    {"*", "0.0.0", true},
    {"*", "99.1.2", true},
    {"*", "1.0.0-alpha", false},  // a pre-release needs a bound naming its core
    {"1.2.3", "1.2.3", true},
    {"1.2.3", "1.2.4", false},
    {"=1.2.3", "1.2.3", true},
    {"1.2.3", "1.2.3+build.7", true},  // build metadata is ignored
    {"^1.2.3", "1.2.3", true},
    {"^1.2.3", "1.9.0", true},
    {"^1.2.3", "2.0.0", false},
    {"^1.2.3", "1.2.2", false},
    {"^1.2.3", "2.0.0-alpha", false},
    {"^1.2.3", "1.3.0-beta", false},
    {"^1.2.3-beta.2", "1.2.3-beta.4", true},
    {"^1.2.3-beta.2", "1.2.3-beta.1", false},
    {"^1.2.3-beta.2", "1.2.4-beta.2", false},
    {"^1.2.3-beta.2", "1.2.3", true},
    {"^0.2.3", "0.2.9", true},
    {"^0.2.3", "0.3.0", false},
    {"^0.2.3", "0.2.2", false},
    {"^0.0.3", "0.0.3", true},
    {"^0.0.3", "0.0.4", false},
    {"^0.0.0", "0.0.0", true},
    {"^0.0.0", "0.0.1", false},
    {"~1.2.3", "1.2.9", true},
    {"~1.2.3", "1.3.0", false},
    {"~1.2.3", "1.2.2", false},
    {"~0.2.3", "0.2.4", true},
    {"~0.2.3", "0.3.0", false},
    {"~1.2.3-rc.1", "1.2.3-rc.2", true},
    {"~1.2.3-rc.1", "1.2.4-rc.1", false},
    {">=1.0.0", "1.0.0", true},
    {">=1.0.0", "0.9.9", false},
    {">1.0.0", "1.0.0", false},
    {">1.0.0", "1.0.1", true},
    {"<2.0.0", "1.99.99", true},
    {"<2.0.0", "2.0.0", false},
    {"<2.0.0", "2.0.0-alpha", false},
    {"<=2.0.0", "2.0.0", true},
    {"<=2.0.0", "2.0.1", false},
    {">=2.1.0 <3.0.0", "2.3.1", true},
    {">=2.1.0 <3.0.0", "2.0.0", false},
    {">=2.1.0 <3.0.0", "3.0.0", false},
    {">=2.1.0   <3.0.0", "2.5.0", true},  // runs of spaces
    {"^1.0.0 || ^2.0.0", "2.4.0", true},
    {"^1.0.0 || ^2.0.0", "3.0.0", false},
    {"^1.0.0||^3.0.0", "3.1.0", true},
    {"1.0.0 || 2.0.0 || 3.0.0", "2.0.0", true},
    {"1.0.0 || 2.0.0 || 3.0.0", "2.0.1", false},
    {">=1.0.0-alpha", "1.0.0-alpha", true},
    {">=1.0.0-alpha", "1.0.0-beta", true},
    {">=1.0.0-alpha", "1.0.1-alpha", false},  // other core with a pre-release
    {">=1.0.0-alpha", "1.0.1", true},
    {">=1.0.0-alpha.1", "1.0.0-alpha.beta", true},  // alphanumeric above numeric
    {">=1.0.0-alpha.beta", "1.0.0-alpha.1", false},
    {">=1.0.0-alpha.2", "1.0.0-alpha.10", true},  // numeric identifiers compare as numbers
    {">=1.0.0-rc.1 <1.0.0", "1.0.0-rc.3", true},
    {"<1.0.0-rc.1", "1.0.0-beta", true},
    {"<1.0.0-rc.1", "1.0.0-rc.1", false},
    {">1.0.0-alpha <1.0.0-beta", "1.0.0-alpha.1", true},
    {"1.0.0-alpha", "1.0.0-alpha", true},
    {"1.0.0-alpha", "1.0.0-alpha+exp", true},
    {"^18446744073709551614.0.0", "18446744073709551614.5.0", true},
};

constexpr std::string_view kBadVersions[] = {
    "",        "1",       "1.2",     "1.2.3.4", "01.2.3",   "1.02.3", "1.2.03",  "v1.2.3", "1.2.3-",
    "1.2.3+",  "1.2.3-a..b", "1.2.3-01", "1.2.3-a_b", "-1.2.3", "1.2.-3", " 1.2.3", "1.2.3 ",
    "18446744073709551616.0.0",
};

constexpr std::string_view kBadRanges[] = {
    "", " ", "||", "^1.2.3 ||", "^", "~", ">=", "1.2", "x", "1.x", ">= 1.2.3", "^v1.0.0", "^1.0.0 & 2.0.0",
    "^18446744073709551615.0.0",
};

}  // namespace

TEST_CASE("SemVer precedence follows SemVer 2.0.0 section 11", kTags) {
  // The ordered list of the SemVer specification, then the core ordering.
  constexpr std::string_view kOrdered[] = {"1.0.0-alpha",      "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-beta",
                                           "1.0.0-beta.2",     "1.0.0-beta.11", "1.0.0-rc.1",       "1.0.0",
                                           "1.0.1",            "1.1.0",         "2.0.0",            "10.0.0"};
  for (std::size_t i = 0; i + 1 < std::size(kOrdered); ++i) {
    INFO(kOrdered[i] << " < " << kOrdered[i + 1]);
    const auto a = SemVer::parse(kOrdered[i]);
    const auto b = SemVer::parse(kOrdered[i + 1]);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(*a < *b);
  }
  CHECK(*SemVer::parse("1.0.0+a") == *SemVer::parse("1.0.0+b"));
  CHECK(SemVer::parse("1.2.3-rc.1+build.5")->to_string() == "1.2.3-rc.1+build.5");
}

TEST_CASE("SemVer refuses malformed versions", kTags) {
  for (const auto text : kBadVersions) {
    INFO("'" << text << "'");
    CHECK_FALSE(SemVer::parse(text));
  }
  CHECK_FALSE(SemVer::parse(std::string(kMaxVersionText + 1, '1')));
}

TEST_CASE("Range contains follows the npm subset, pre-release edges included", kTags) {
  STATIC_REQUIRE(std::size(kRangeCases) >= 60);
  for (const auto& c : kRangeCases) {
    INFO(c.range << " contains " << c.version);
    const auto range = Range::parse(c.range);
    const auto version = SemVer::parse(c.version);
    REQUIRE(range);
    REQUIRE(version);
    CHECK(range->contains(*version) == c.expected);
  }
}

TEST_CASE("Range refuses text outside the grammar and past its caps", kTags) {
  for (const auto text : kBadRanges) {
    INFO("'" << text << "'");
    CHECK_FALSE(Range::parse(text));
  }
  std::string sets = "1.0.0";
  for (std::size_t i = 1; i < kMaxRangeSets; ++i) {
    sets += "||1.0.0";
  }
  CHECK(Range::parse(sets));                // at the cap
  CHECK_FALSE(Range::parse(sets + "||1.0.0"));  // one past
  std::string words = "1.0.0";
  for (std::size_t i = 1; i < kMaxRangeComparators; ++i) {
    words += " 1.0.0";
  }
  CHECK(Range::parse(words));
  CHECK_FALSE(Range::parse(words + " 1.0.0"));
  CHECK_FALSE(Range::parse(std::string(kMaxRangeText + 1, ' ')));
}

TEST_CASE("Range intersect keeps the versions in both", kTags) {
  const auto a = Range::parse("^2.0.0");
  const auto b = Range::parse(">=2.1.0 <3.0.0");
  const auto both = Range::intersect(*a, *b);
  REQUIRE(both);
  CHECK(both->contains(*SemVer::parse("2.3.1")));
  CHECK_FALSE(both->contains(*SemVer::parse("2.0.5")));
  CHECK_FALSE(both->contains(*SemVer::parse("3.0.0")));
  const auto none = Range::intersect(*Range::parse("^2.0.0"), *Range::parse("^3.0.0"));
  REQUIRE(none);
  CHECK_FALSE(none->contains(*SemVer::parse("2.9.9")));
  CHECK_FALSE(none->contains(*SemVer::parse("3.0.0")));
  CHECK(Range::intersect(Range{}, *a)->contains(*SemVer::parse("2.0.0")));
  CHECK(both->to_string() == ">=2.0.0 <3.0.0-0 >=2.1.0 <3.0.0");
}

TEST_CASE("Range intersect refuses a product past its cap", kTags) {
  std::string text = "1.0.0";
  for (std::size_t i = 1; i < kMaxRangeSets; ++i) {
    text += "||1.0.0";
  }
  const auto r64 = Range::parse(text);  // 64 alternatives
  REQUIRE(r64);
  CHECK(Range::intersect(*r64, *r64));  // 4096: at the cap
  const auto r65 = Range::intersect(*r64, *Range::parse("1.0.0||2.0.0"));
  REQUIRE(r65);  // 128
  CHECK_FALSE(Range::intersect(*r65, *r64));  // 8192: past it
}

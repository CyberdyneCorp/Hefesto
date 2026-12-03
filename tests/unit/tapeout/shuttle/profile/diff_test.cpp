// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tapeout-shuttle-packages: what changed between two profile versions
// (scenario "Profile update"; design D5 "Staleness").

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/tapeout/shuttle/profile/diff.hpp"
#include "profile_test_support.hpp"

namespace shuttle = hefesto::tapeout::shuttle;
using shuttle::test::builtin;

TEST_CASE("Profile update: the summary of what changed", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  shuttle::ProgramProfile v7 = builtin("tinytapeout-sky130A");
  v7.version = 7;
  // The built-in table already lists 8x4 (Q-TAPEOUT-100); version 7 is the table without it.
  REQUIRE(v7.slots.back().name == "8x4");
  v7.slots.pop_back();
  shuttle::ProgramProfile v8 = v7;
  v8.version = 8;
  v8.slots.push_back(shuttle::Slot{"8x4", 1378.16, 511.36, {}, "tech/sky130A/def/tt_block_8x4_pg.def"});
  v8.slots[0].height_um = 111.6;  // 1x1 changed
  v8.checks.erase(v8.checks.begin() + 3);  // KLayout offgrid removed
  v8.layers.forbidden.push_back(shuttle::LayerRef{"met4.drawing", {}, {}});
  v8.requirements.fill = true;
  v8.package.push_back(shuttle::PackageEntry{"docs/datasheet.pdf", shuttle::Generator::copy, false, "docs/datasheet.pdf"});

  const shuttle::ProfileDiff diff = shuttle::diff_profiles(v7, v8);
  CHECK(diff.slots.added == std::vector<std::string>{"8x4"});
  CHECK(diff.slots.changed == std::vector<std::string>{"1x1"});
  CHECK(diff.checks.removed == std::vector<std::string>{"klayout-offgrid"});
  CHECK_FALSE(diff.checks_reordered);
  CHECK(diff.layers == std::vector<std::string>{"forbidden"});
  CHECK(diff.requirements == std::vector<std::string>{"fill"});
  CHECK(diff.package.added == std::vector<std::string>{"docs/datasheet.pdf"});
  CHECK(diff.summary() ==
        "tinytapeout-sky130A version 7 -> 8\n"
        "slots: added 8x4; changed 1x1\n"
        "layers: changed forbidden\n"
        "checks: removed klayout-offgrid\n"
        "package: added docs/datasheet.pdf\n"
        "requires: changed fill");
}

TEST_CASE("Profile update: reordered checks and an unchanged profile",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const shuttle::ProgramProfile from = builtin("chipfoundry-caravel");
  shuttle::ProgramProfile to = from;
  to.version = 2;
  CHECK(shuttle::diff_profiles(from, to).empty());
  CHECK(shuttle::diff_profiles(from, to).summary() ==
        "chipfoundry-caravel version 1 -> 2: no change to pdk, top, slots, layers, checks, package, requires or "
        "metadata_schema");
  std::swap(to.checks[0], to.checks[1]);
  const shuttle::ProfileDiff diff = shuttle::diff_profiles(from, to);
  CHECK(diff.checks.empty());
  CHECK(diff.checks_reordered);
  CHECK(diff.summary() == "chipfoundry-caravel version 1 -> 2\nchecks: order changed");
}

// Regression (round-1 review): a version that changed only the PDK, the top
// rule or the metadata schema was summarised as "no change".
TEST_CASE("Profile update: a change to only the PDK, top rule or metadata schema is named",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const shuttle::ProgramProfile from = builtin("tinytapeout-sky130A");
  shuttle::ProgramProfile to = from;
  to.version = 2;
  to.pdk.variants.emplace_back("sky130B");
  CHECK(shuttle::diff_profiles(from, to).members == std::vector<std::string>{"pdk"});
  CHECK(shuttle::diff_profiles(from, to).summary() == "tinytapeout-sky130A version 1 -> 2\nchanged pdk");
  to = from;
  to.top.pattern = "tt_um_x*";
  REQUIRE(to.metadata.has_value());
  to.metadata->schema_version = "7";
  const shuttle::ProfileDiff diff = shuttle::diff_profiles(from, to);
  CHECK_FALSE(diff.empty());
  CHECK(diff.members == std::vector<std::string>{"top", "metadata_schema"});
  CHECK(diff.summary() == "tinytapeout-sky130A version 1 -> 1\nchanged top, metadata_schema");
}

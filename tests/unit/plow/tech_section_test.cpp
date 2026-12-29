// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plowing` technology section (capability plow, "plowing technology
// section"; m12-plowing tasks.md 4.1): fixed, covered and drag sets, space
// removed, contacts added to fixed at the section's end, Magic's
// `Malformed line` and `Illegal keyword` messages (PLOW-TECH-001), never a
// failed load; the scmos sets and the three pinned PDKs (empty sections).
// Owner: PTECH.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>

#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "plow_fixture.hpp"
#include "reference_data.hpp"

namespace tech = hefesto::tech;
using hefesto::plow::test::Loaded;
using hefesto::plow::test::plow_tech;

#define SECTION_TAGS "[cap:plow][req:plowing technology section]"

TEST_CASE("Contacts are fixed", SECTION_TAGS) {
  for (const bool compat : {true, false}) {
    const Loaded t = plow_tech("    fixed nfet\n", {}, compat);
    REQUIRE(t.ok());
    const tech::PlowTypes& sets = t.tech->plow_types();
    CHECK(sets.section_read);
    CHECK(sets.fixed == t.mask({"nfet", "m2c"}));
    CHECK(sets.contacts == t.mask({"m2c"}));
    CHECK(sets.covered.empty());
    CHECK(sets.drag.empty());
  }
}

TEST_CASE("plowing lines fill the three sets without space", SECTION_TAGS) {
  const Loaded t = plow_tech("    fixed nfet,space\n    covered nfet\n    drag nfet,poly\n");
  REQUIRE(t.ok());
  const tech::PlowTypes& sets = t.tech->plow_types();
  CHECK_FALSE(sets.fixed.test(tech::kSpace));
  CHECK(sets.covered == t.mask({"nfet"}));
  CHECK(sets.drag == t.mask({"nfet", "poly"}));
  CHECK(t.count("PLOW-TECH-001") == 0);
}

TEST_CASE("malformed plowing lines are reported and skipped", SECTION_TAGS) {
  for (const bool compat : {true, false}) {
    const Loaded t = plow_tech("    fixed\n    fixed nfet extra\n    stretchy nfet\n    covered nfet\n", {}, compat);
    REQUIRE(t.ok());  // PlowTechLine returns TRUE: the load never fails
    CHECK(t.count("PLOW-TECH-001") == 3);
    CHECK(t.said("PLOW-TECH-001", "Malformed line"));
    CHECK(t.said("PLOW-TECH-001", "Illegal keyword \"stretchy\"."));
    CHECK(t.tech->plow_types().covered == t.mask({"nfet"}));
    // The lines stay in the raw section.
    const auto& raw = t.tech->raw_sections();
    const auto it = std::find_if(raw.begin(), raw.end(), [](const auto& s) { return s.name == "plowing"; });
    REQUIRE(it != raw.end());
    CHECK(it->lines.size() == 4);
  }
}

TEST_CASE("a technology without a plowing section has empty sets", SECTION_TAGS) {
  const Loaded t = plow_tech({});
  REQUIRE(t.ok());
  CHECK(t.tech->plow_types() == tech::PlowTypes{});
}

TEST_CASE("scmos plowing sets", SECTION_TAGS) {
  const std::filesystem::path scmos{HEFESTO_SCMOS_TECH};
  if (!std::filesystem::exists(scmos)) {
    SKIP("scmos.tech is generated from build/ref/magic");
  }
  const Loaded t = hefesto::plow::test::load_text(hefesto::plow::test::read_text(scmos));
  REQUIRE(t.ok());
  CHECK(t.count("PLOW-TECH-001") == 0);
  const tech::PlowTypes& sets = t.tech->plow_types();
  // fixed allFet,glass,pad / covered allFet / drag allFet, plus the contacts.
  CHECK(sets.fixed.test(t.type("glass")));
  CHECK(sets.fixed.test(t.type("pad")));
  CHECK(sets.fixed.contains(sets.covered));
  CHECK(sets.covered == sets.drag);
  CHECK(sets.covered.test(t.type("nfet")));
  CHECK(sets.fixed.test(t.type("m2contact")));
  CHECK_FALSE(sets.covered.test(t.type("m2contact")));
}

TEST_CASE("the pinned PDKs load with no plowing message", SECTION_TAGS) {
  namespace ref = hefesto::test;
  for (const auto* pdk : {&ref::kSky130A, &ref::kGf180mcuD, &ref::kIhpSg13g2}) {
    const auto file = ref::pinned_tech(*pdk);
    if (!file) {
      continue;  // not in .cache/pdks
    }
    INFO(file->string());
    hefesto::platform::LocalFileSystem local;
    hefesto::diag::CollectingSink sink;
    const auto loaded = tech::load_technology(local, file->string(), tech::LoadOptions{}, sink);
    for (const auto& d : sink.snapshot()) {
      CHECK(d.code != "PLOW-TECH-001");
    }
    REQUIRE(loaded.ok());
    // Q-LEGACY-62: their sections are empty, so only the contacts are fixed.
    const tech::PlowTypes& sets = loaded.value()->plow_types();
    CHECK(sets.section_read);
    CHECK(sets.covered.empty());
    CHECK(sets.drag.empty());
    CHECK(sets.fixed == sets.contacts);
    CHECK_FALSE(sets.contacts.empty());
  }
}

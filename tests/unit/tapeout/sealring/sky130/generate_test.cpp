// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// generate_sky130 end to end on synthetic templates in an in-memory PDK:
// the three outputs, the no-overwrite rule in both magic-compat modes
// (Q-TAPEOUT-39), deterministic GDS bytes apart from the date records
// ("iPad generation"), an interrupt writing nothing, and the private
// technology leaving the session's alone. The TAPEOUT-SEAL-01..04 and -15
// replays wait for the G1-SKY captures (see golden_replay_test.cpp).
// Owner: SKY.

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <map>
#include <string>

#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"
#include "hefesto/tech/technology.hpp"
#include "reference_data.hpp"
#include "sealring_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace sky = hefesto::tapeout::sealring::sky130;
namespace test = hefesto::tapeout::sealring::test;
namespace platform = hefesto::platform;

namespace {

sr::RingRequest square(std::string_view dir, bool force = false) {
  sr::RingRequest r;
  r.recipe = "sky130A";
  r.width = sr::Decimal::microns(1000);
  r.height = sr::Decimal::microns(1000);
  r.dir = std::string{dir};
  r.force = force;
  return r;
}

hefesto::diag::Outcome<sr::GeneratedRing> generate(test::Console& c, const sr::RingRequest& r,
                                                   const std::atomic<bool>* cancel = nullptr) {
  sky::GenerationHost host{c.registry, c.services.view(), c.project.compat.magic_compat};
  return sky::generate_sky130(r, sky::pdk_paths_for(*c.editor.technology), host, sr::CancelToken{cancel});
}

}  // namespace

TEST_CASE("generation writes the GDS, the abstract view and the corner", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  test::Console c;
  const auto ring = generate(c, square("/out"));
  INFO((ring.ok() ? std::string{} : ring.error().code + ": " + ring.error().text));
  REQUIRE(ring.ok());
  CHECK(ring.value().top_cell == "advSeal_6um_gen");
  REQUIRE(ring.value().files.size() == 3);
  CHECK(ring.value().geometry.outer == hefesto::db::Rect{0, 0, 1'012'000, 1'012'000});
  const std::string gds = c.file("/out/advSeal_6um_gen.gds");
  CHECK(gds.size() > 100);
  CHECK(gds.find("advSeal_6um_gen") != std::string::npos);
  CHECK(gds.find("seal_ring_corner") != std::string::npos);
  CHECK(c.file("/out/advSeal_6um_gen.mag") == sky::abstract_top_text(sky::sky130_dims(1000, 1000, false), "sky130A"));
  CHECK(c.file("/out/seal_ring_corner_abstract.mag").find("rect 895 345 50600 355\n") != std::string::npos);
  // The private technology never replaces the session's.
  CHECK(c.editor.technology->name() == "sky130A");
}

TEST_CASE("Existing output without force", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c;
    c.compat(compat);
    REQUIRE(c.fs().create_directories("/out").ok());
    REQUIRE(c.fs().write_atomic("/out/advSeal_6um_gen.gds", "user data").ok());
    const auto refused = generate(c, square("/out"));
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "TAPEOUT-SEALRING-020");
    CHECK(refused.error().text == "/out/advSeal_6um_gen.gds already exists; use -force to replace it");
    // Every target is checked before anything is written.
    CHECK(c.file("/out/advSeal_6um_gen.gds") == "user data");
    CHECK_FALSE(c.exists("/out/advSeal_6um_gen.mag"));
    CHECK_FALSE(c.exists("/out/seal_ring_corner_abstract.mag"));
    // The last target alone blocks too.
    REQUIRE(c.fs().remove("/out/advSeal_6um_gen.gds").ok());
    REQUIRE(c.fs().write_atomic("/out/seal_ring_corner_abstract.mag", "mine").ok());
    CHECK(generate(c, square("/out")).error().text.starts_with("/out/seal_ring_corner_abstract.mag"));
    CHECK_FALSE(c.exists("/out/advSeal_6um_gen.gds"));
    // -force replaces them.
    REQUIRE(generate(c, square("/out", true)).ok());
    CHECK(c.file("/out/seal_ring_corner_abstract.mag") != "mine");
  }
}

TEST_CASE("iPad generation", "[cap:tapeout-seal-ring][req:Reference generator host mechanics]") {
  // In-process generation, no temporary folder in the user's file system,
  // and the same GDS bytes on every run apart from the date records (the
  // three-platform comparison is the CI replay of TAPEOUT-SEAL-01).
  test::Console c;
  REQUIRE(generate(c, square("/one")).ok());
  REQUIRE(generate(c, square("/two")).ok());
  CHECK(test::without_dates(c.file("/one/advSeal_6um_gen.gds")) ==
        test::without_dates(c.file("/two/advSeal_6um_gen.gds")));
  auto listed = c.fs().list("/");
  REQUIRE(listed.ok());
  for (const platform::Path& entry : listed.value()) {
    INFO(entry.string());
    CHECK((entry.filename() == "pdk" || entry.filename() == "one" || entry.filename() == "two"));
  }
}

TEST_CASE("an interrupted generation writes nothing", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  test::Console c;
  std::atomic<bool> interrupt{true};
  const auto stopped = generate(c, square("/out"), &interrupt);
  REQUIRE_FALSE(stopped.ok());
  CHECK(stopped.error().code == "UI-INTERRUPT-001");
  CHECK_FALSE(c.exists("/out/advSeal_6um_gen.gds"));
  CHECK_FALSE(c.exists("/out/advSeal_6um_gen.mag"));
  CHECK_FALSE(c.exists("/out/seal_ring_corner_abstract.mag"));
}

TEST_CASE("missing templates stop generation before any write", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  test::Console c{"sky130A", false};
  const auto missing = generate(c, square("/out"));
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.error().code == "TAPEOUT-SEALRING-010");
  CHECK_FALSE(c.exists("/out"));
}

TEST_CASE("generation from the pinned PDK's templates", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  const auto variant = hefesto::test::pinned_sky130a();
  if (!variant) {
    SKIP("the pinned sky130A PDK is not in .cache/pdks (scripts/fetch_pdk.py sky130); synthetic templates only");
  }
  test::Console c{"sky130A", false};
  std::map<std::string, std::string> files;
  platform::LocalFileSystem disk;
  const platform::Path dir = *variant / "libs.tech/magic/seal_ring_generator";
  for (const auto& entry : test::synthetic_templates()) {
    auto text = disk.read(dir / entry.first);
    REQUIRE(text.ok());
    files[entry.first] = text.value();
  }
  c.install_templates(test::kPdkMagic / "seal_ring_generator", files);
  const auto ring = generate(c, square("/out"));
  INFO((ring.ok() ? std::string{} : ring.error().code + ": " + ring.error().text));
  REQUIRE(ring.ok());
  const std::string gds = c.file("/out/advSeal_6um_gen.gds");
  for (const std::string_view cell : {"advSeal_6um_gen", "seal_ring_corner", "seal_ring_slots_array", "sealring_slots",
                                      "nikon_sealring_shape", "sr_polygon00039"}) {
    INFO(cell);
    CHECK(gds.find(cell) != std::string::npos);
  }
  CHECK(c.file("/out/seal_ring_corner_abstract.mag").find("rect 895 345 50600 355\n") != std::string::npos);
}

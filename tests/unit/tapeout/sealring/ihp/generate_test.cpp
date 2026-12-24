// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// generate_ihp and `sealring generate ihp-sg13g2` on the pinned ihp-sg13g2
// technology (skipped without the `ihp` set): the saved cells against the
// captured TAPEOUT-SEAL-06, -10 and -12 outputs (timestamps masked), the
// no-overwrite rule (Q-TAPEOUT-39), the version key (TAPEOUT-SEALRING-011)
// and the both-mode rules Q-TAPEOUT-33 and -34.
// Owner: IHP.

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <string>

#include "hefesto/tapeout/sealring/ihp/ihp.hpp"
#include "ihp_fixture.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace ihp = hefesto::tapeout::sealring::ihp;
namespace test = hefesto::tapeout::sealring::test;

namespace {

constexpr const char* kNoPdk = "the pinned ihp-sg13g2 PDK is not in .cache/pdks (scripts/fetch_pdk.py ihp)";

sr::RingRequest request(sr::Decimal w, sr::Decimal h, std::string_view dir, sr::Decimal e = {}) {
  sr::RingRequest r;
  r.recipe = "ihp-sg13g2";
  r.width = w;
  r.height = h;
  r.separation = e;
  r.dir = std::string{dir};
  return r;
}

hefesto::diag::Outcome<sr::GeneratedRing> generate(test::Console& c, const sr::RingRequest& r,
                                                   const std::atomic<bool>* cancel = nullptr) {
  ihp::GenerationHost host{c.registry, c.services.view(), c.project.compat.magic_compat};
  return ihp::generate_ihp(r, sr::sky130::pdk_paths_for(*c.editor.technology), host, nullptr,
                           sr::CancelToken{cancel});
}

void check_against_golden(test::Console& c, std::string_view case_id, std::string_view dir, std::string_view file) {
  INFO(case_id << " " << file);
  const auto expected = test::golden_expected(case_id, file);
  REQUIRE(expected.has_value());
  CHECK(test::without_timestamps(c.file(std::string{dir} + "/" + std::string{file})) ==
        test::without_timestamps(*expected));
}

}  // namespace

TEST_CASE("the saved IHP cells match generate_seal.py's", "[cap:tapeout-seal-ring][req:IHP seal ring assembly][req:IHP seal ring cells]") {
  auto c = test::ihp_console();
  if (!c) {
    SKIP(kNoPdk);
  }
  // TAPEOUT-SEAL-12: generate_seal.py 1000 1500 5.
  const auto ring = generate(*c, request(sr::Decimal::microns(1000), sr::Decimal::microns(1500), "/out",
                                         sr::Decimal::microns(5)));
  INFO((ring.ok() ? std::string{} : ring.error().code + ": " + ring.error().text));
  REQUIRE(ring.ok());
  CHECK(ring.value().top_cell == "sealring_complete");
  CHECK(ring.value().files.size() == 4);
  for (const std::string_view file : {"sealring_complete.mag", "sealring_side_topbottom.mag",
                                      "sealring_side_leftright.mag", "sealring_corner.mag"}) {
    check_against_golden(*c, "TAPEOUT-SEAL-12", "/out", file);
  }
}

TEST_CASE("the native side and corner cells save as the scripts do", "[cap:tapeout-seal-ring][req:IHP seal ring cells]") {
  auto c = test::ihp_console();
  if (!c) {
    SKIP(kNoPdk);
  }
  // TAPEOUT-SEAL-10 sources the scripts for a 1000 um square frame; the side
  // cell and the corner do not depend on Q-TAPEOUT-33.
  const auto ring = generate(*c, request(sr::Decimal::microns(1000), sr::Decimal::microns(1000), "/sq"));
  REQUIRE(ring.ok());
  check_against_golden(*c, "TAPEOUT-SEAL-10", "/sq", "sealring_side.mag");
  check_against_golden(*c, "TAPEOUT-SEAL-10", "/sq", "sealring_corner.mag");
  check_against_golden(*c, "TAPEOUT-SEAL-06", "/sq", "sealring_corner.mag");
}

TEST_CASE("a square IHP frame is closed in both modes", "[cap:tapeout-seal-ring][req:IHP seal ring assembly]") {
  // Q-TAPEOUT-33 (fix, both modes): the north corners sit at iwidth - 1360,
  // not one separation higher as in the capture of TAPEOUT-SEAL-10.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    auto c = test::ihp_console();
    if (!c) {
      SKIP(kNoPdk);
    }
    c->compat(compat);
    const auto r = c->run("sealring generate ihp-sg13g2 1000 -magic -dir /sq");
    INFO(test::first_code(r) << ": " << test::first_text(r));
    REQUIRE(r.ok());
    const std::string complete = c->file("/sq/sealring_complete.mag");
    // ne: box position iwidth - 1360 = 200800; rotated 180 its bbox -4200..1440 puts the origin at 205000
    // internal units on both axes. magic-compat ON saves at the reduced scale
    // as Magic does (102500); OFF keeps `magscale 1 2` (the .mag writer's
    // own rule), the same geometry.
    CHECK(complete.find("use sealring_corner  sealring_corner_ne\n") != std::string::npos);
    INFO(complete);
    CHECK(complete.find(compat ? "transform -1 0 102500 0 -1 102500\n" : "transform -1 0 205000 0 -1 205000\n") !=
          std::string::npos);
  }
}

TEST_CASE("1000 and 1000.0 give one side cell in both modes", "[cap:tapeout-seal-ring][req:IHP seal ring assembly]") {
  // Q-TAPEOUT-34 (fix, both modes): the reference compares the strings.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    auto c = test::ihp_console();
    if (!c) {
      SKIP(kNoPdk);
    }
    c->compat(compat);
    REQUIRE(c->run("sealring generate ihp-sg13g2 1000 1000.0 -magic -dir /two").ok());
    CHECK(c->exists("/two/sealring_side.mag"));
    CHECK_FALSE(c->exists("/two/sealring_side_topbottom.mag"));
    CHECK_FALSE(c->exists("/two/sealring_side_leftright.mag"));
  }
}

TEST_CASE("IHP output exists", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  auto c = test::ihp_console();
  if (!c) {
    SKIP(kNoPdk);
  }
  REQUIRE(c->fs().create_directories("/out").ok());
  REQUIRE(c->fs().write_atomic("/out/sealring_complete.mag", "mine\n").ok());
  const auto r = c->run("sealring generate ihp-sg13g2 1000 -magic -dir /out");
  REQUIRE_FALSE(r.ok());
  CHECK(test::first_code(r) == "TAPEOUT-SEALRING-020");
  CHECK(test::first_text(r).find("sealring_complete.mag") != std::string::npos);
  CHECK(c->file("/out/sealring_complete.mag") == "mine\n");
  CHECK_FALSE(c->exists("/out/sealring_side.mag"));
  CHECK_FALSE(c->exists("/out/sealring_corner.mag"));
  REQUIRE(c->run("sealring generate ihp-sg13g2 1000 -magic -dir /out -force").ok());
  CHECK(c->file("/out/sealring_complete.mag") != "mine\n");
}

TEST_CASE("other IHP scripts without an interpreter write nothing", "[cap:tapeout-seal-ring][req:IHP seal ring cells]") {
  // "Other IHP version on iPadOS": the scripts' digests differ and PDK
  // scripts may not run (no interpreter is given): TAPEOUT-SEALRING-011.
  auto c = test::ihp_console();
  if (!c) {
    SKIP(kNoPdk);
  }
  REQUIRE(c->fs().write_atomic(test::kIhpMagic / "sealring_side.tcl", "# another version\n").ok());
  const auto ring = generate(*c, request(sr::Decimal::microns(1000), sr::Decimal::microns(1000), "/out"));
  REQUIRE_FALSE(ring.ok());
  CHECK(ring.error().code == "TAPEOUT-SEALRING-011");
  CHECK_FALSE(c->exists("/out"));
}

TEST_CASE("an interrupted IHP generation writes nothing", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  auto c = test::ihp_console();
  if (!c) {
    SKIP(kNoPdk);
  }
  std::atomic<bool> stop{true};
  const auto ring = generate(*c, request(sr::Decimal::microns(1000), sr::Decimal::microns(1000), "/out"), &stop);
  REQUIRE_FALSE(ring.ok());
  CHECK(ring.error().code == "UI-INTERRUPT-001");
  CHECK_FALSE(c->exists("/out"));
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "sky130 seal ring assembly": reading the templates under the caps
// (Q-TAPEOUT-35, -41), the reference's token substitution and slot-array
// rewrite, and the two top cells, on synthetic templates always and on the
// pinned PDK's when .cache/pdks has sky130A (skipped with a note otherwise).
// Owner: SKY.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"
#include "reference_data.hpp"
#include "sealring_fixture.hpp"

namespace sky = hefesto::tapeout::sealring::sky130;
namespace platform = hefesto::platform;
namespace test = hefesto::tapeout::sealring::test;

namespace {

sky::PdkPaths memory_pdk(platform::MemoryFileSystem& fs) {
  const sky::PdkPaths pdk{test::kPdkMagic, "sky130A"};
  REQUIRE(fs.create_directories(sky::template_dir(pdk)).ok());
  for (const auto& [name, text] : test::synthetic_templates()) {
    REQUIRE(fs.write_atomic(sky::template_dir(pdk) / name, text).ok());
  }
  return pdk;
}

}  // namespace

TEST_CASE("token substitution replaces every occurrence in the reference's order",
          "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  const std::vector<std::pair<std::string, std::string>> tokens = {
      {"51200", "101200"}, {"51210", "101200"}, {"256000", "506000"}};
  CHECK(sky::substitute_tokens("rect 0 0 51200 51210\nbox 51200 x51200y\n", tokens) ==
        "rect 0 0 101200 101200\nbox 101200 x101200y\n");
  // Substring replacement in order: a value made by an earlier token is
  // replaced again by a later one, as re.sub chains in the reference
  // (swidth = 256000 for fwidth = 2560 becomes swidthx5).
  CHECK(sky::substitute_tokens("rect 51200\n", {{"51200", "256000"}, {"256000", "1280000"}}) == "rect 1280000\n");
  // splitlines(): "\r\n", "\r" and a missing last newline all become "\n".
  CHECK(sky::substitute_tokens("a 51200\r\nb\rc", tokens) == "a 101200\nb\nc\n");
  CHECK(sky::substitute_tokens("", tokens).empty());
}

TEST_CASE("slot arrays span the ring", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  const std::string array = test::synthetic_templates().at("seal_ring_slots_array.mag");
  const std::string rewritten = sky::rewrite_slot_arrays(array, 38, 40);
  // The first array line follows sealring_slots_Y (nslotsY), the second
  // follows the line containing slots_X (nslotsX).
  const auto y = rewritten.find("array 0 40 5000 0 0 430\n");
  const auto x = rewritten.find("array 0 38 5000 0 0 430\n");
  REQUIRE(y != std::string::npos);
  REQUIRE(x != std::string::npos);
  CHECK(y < rewritten.find("slots_X"));
  CHECK(x > rewritten.find("slots_X"));
}

TEST_CASE("Mirrored corners", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  // W = H = 1000: dwidth = dheight = 202400, swidth = sheight = 101200.
  const sky::Sky130Dims d = sky::sky130_dims(1000, 1000, false);
  const std::string top = sky::gds_top_text(d);
  CHECK(top.starts_with("magic\ntech sky130seal_ring\nmagscale 1 2\ntimestamp 1584630000\n"));
  CHECK(top.find("use seal_ring_corner seal_ring_corner_2\ntimestamp 1584562315\n"
                 "transform -1 0 202400 0 -1 202400\nbox -30480 -30480 101200 101200\n") != std::string::npos);
  // The six instances, in the reference's order.
  std::vector<std::string> ids;
  for (std::size_t at = top.find("use "); at != std::string::npos; at = top.find("use ", at + 1)) {
    const auto end = top.find('\n', at);
    ids.push_back(top.substr(top.rfind(' ', end) + 1, end - top.rfind(' ', end) - 1));
  }
  CHECK(ids == std::vector<std::string>{"seal_ring_corner_0", "seal_ring_corner_3", "seal_ring_corner_1",
                                        "seal_ring_corner_2", "seal_ring_slots_array_0", "seal_ring_slots_array_1"});
  CHECK(top.find("transform -1 0 202400 0 1 0\n") != std::string::npos);
  CHECK(top.find("transform 1 0 0 0 -1 202400\n") != std::string::npos);
  CHECK(top.ends_with("box 285 285 101200 101200\n<< end >>\n"));
}

TEST_CASE("abstract view in the variant's technology", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  const sky::Sky130Dims d = sky::sky130_dims(1000, 1000, false);
  const std::string abstract = sky::abstract_top_text(d, "sky130B");
  CHECK(abstract.starts_with("magic\ntech sky130B\ntimestamp 1584566829\n"));
  CHECK(abstract.find("magscale") == std::string::npos);
  CHECK(abstract.find("use seal_ring_corner_abstract seal_ring_corner_abstract_2\ntimestamp 1584566221\n"
                      "transform -1 0 101200 0 -1 101200\nbox 0 0 50600 50600\n") != std::string::npos);
  CHECK(abstract.ends_with("<< properties >>\nstring LEFview no_prefix\nstring GDS_FILE advSeal_6um_gen.gds\n"
                           "string GDS_START 0\nstring FIXED_BBOX 0 0 101200 101200\n<< end >>\n"));
}

// sky130_gen_sealring.py writes `tech sky130A` for every variant (line 263),
// and the corner abstract template says sky130A too (TAPEOUT-SEAL-15):
// magic-compat ON copies the reference, OFF names the project's variant.
TEST_CASE("sky130B abstract views name sky130A with magic-compat ON, sky130B OFF",
          "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  platform::MemoryFileSystem fs;
  const auto templates = sky::read_templates(fs, memory_pdk(fs));
  REQUIRE(templates.ok());
  const sky::Sky130Dims d = sky::sky130_dims(1000, 1000, false);
  SECTION("magic-compat ON") {
    CHECK(sky::abstract_tech("sky130B", true) == "sky130A");
    const sky::StretchedCells cells = sky::stretch(templates.value(), d, sky::abstract_tech("sky130B", true));
    CHECK(cells.abstract_top.starts_with("magic\ntech sky130A\n"));
    CHECK(cells.corner_abstract.starts_with("magic\ntech sky130A\ntimestamp 1625444453\n"));
  }
  SECTION("magic-compat OFF") {
    CHECK(sky::abstract_tech("sky130B", false) == "sky130B");
    const sky::StretchedCells cells = sky::stretch(templates.value(), d, sky::abstract_tech("sky130B", false));
    CHECK(cells.abstract_top.starts_with("magic\ntech sky130B\n"));
    CHECK(cells.corner_abstract.starts_with("magic\ntech sky130B\ntimestamp 1625444453\n"));
    CHECK(cells.corner_abstract.find("rect 895 345 50600 355\n") != std::string::npos);
  }
  SECTION("sky130A is unchanged in both modes") {
    CHECK(sky::abstract_tech("sky130A", true) == "sky130A");
    CHECK(sky::abstract_tech("sky130A", false) == "sky130A");
  }
}

TEST_CASE("templates come from the pinned PDK under the caps","[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  platform::MemoryFileSystem fs;
  const sky::PdkPaths pdk = memory_pdk(fs);
  const auto read = sky::read_templates(fs, pdk);
  REQUIRE(read.ok());
  CHECK(read.value().cells.size() == 26);
  CHECK(read.value().cells.front().first == "sr_polygon00007");  // the reference's copy order
  CHECK(read.value().find("seal_ring_corner_abstract") != nullptr);
  CHECK(read.value().tech.starts_with("tech\n"));

  const sky::StretchedCells cells = sky::stretch(read.value(), sky::sky130_dims(1000, 1000, false), "sky130A");
  CHECK(cells.corner_abstract.find("rect 895 345 50600 355\n") != std::string::npos);
  CHECK(cells.corner_abstract.find("rect 145 1095 355 50600\n") != std::string::npos);
  bool polygon39 = false;
  for (const auto& [name, text] : cells.cells) {
    if (name == "sr_polygon00039") {
      polygon39 = text.find("rect 2772 0 506000 6000\n") != std::string::npos;  // swidth x 5
    }
    if (name == "seal_ring_corner") {
      CHECK(text.find("rect 0 0 101200 20320\n") != std::string::npos);
      CHECK(text.find("51210") == std::string::npos);
    }
  }
  CHECK(polygon39);

  SECTION("a missing template is TAPEOUT-SEALRING-010 naming it") {
    REQUIRE(fs.remove(sky::template_dir(pdk) / "sr_polygon00035.mag").ok());
    const auto missing = sky::read_templates(fs, pdk);
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().code == "TAPEOUT-SEALRING-010");
    CHECK(missing.error().text ==
          "seal ring template missing: /pdk/sky130A/libs.tech/magic/seal_ring_generator/sr_polygon00035.mag");
  }
  SECTION("a missing technology is TAPEOUT-SEALRING-010") {
    REQUIRE(fs.remove(sky::template_dir(pdk) / "sky130seal_ring.tech").ok());
    const auto missing = sky::read_templates(fs, pdk);
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().text.ends_with("seal_ring_generator/sky130seal_ring.tech"));
  }
  SECTION("a template over 4 MiB is TAPEOUT-SEALRING-040 naming it") {
    const platform::Path big = sky::template_dir(pdk) / "nikon_sealring_shape.mag";
    REQUIRE(fs.write_atomic(big, std::string((std::size_t{4} << 20U) + 1, 'x')).ok());
    const auto over = sky::read_templates(fs, pdk);
    REQUIRE_FALSE(over.ok());
    CHECK(over.error().code == "TAPEOUT-SEALRING-040");
    CHECK(over.error().text == big.string() + " is larger than the 4 MiB limit");
  }
}

TEST_CASE("the ring's files are capped at 64 MiB in total", "[cap:tapeout-seal-ring][req:Seal ring input limits]") {
  platform::MemoryFileSystem fs;
  REQUIRE(fs.write_atomic("/a", std::string(1000, 'a')).ok());
  hefesto::tapeout::sealring::limits::FileBudget budget;
  budget.total = 1500;  // a scaled-down total cap; the rule is the same at 64 MiB
  REQUIRE(hefesto::tapeout::sealring::limits::read_capped(fs, "/a", budget).ok());
  const auto over = hefesto::tapeout::sealring::limits::read_capped(fs, "/a", budget);
  REQUIRE_FALSE(over.ok());
  CHECK(over.error().code == "TAPEOUT-SEALRING-040");
  CHECK(over.error().text == "the files read for one ring exceed the 64 MiB limit");
  CHECK(hefesto::tapeout::sealring::limits::kMaxRingBytes == std::uint64_t{64} << 20U);
  CHECK(hefesto::tapeout::sealring::limits::kMaxFileBytes == std::uint64_t{4} << 20U);
}

TEST_CASE("the pinned PDK's templates substitute as the reference does", "[cap:tapeout-seal-ring][req:sky130 seal ring assembly]") {
  const auto variant = hefesto::test::pinned_sky130a();
  if (!variant) {
    SKIP("the pinned sky130A PDK is not in .cache/pdks (scripts/fetch_pdk.py sky130); synthetic templates only");
  }
  platform::LocalFileSystem fs;
  const sky::PdkPaths pdk{*variant / "libs.tech/magic", "sky130A"};
  const auto read = sky::read_templates(fs, pdk);
  REQUIRE(read.ok());
  const sky::StretchedCells cells = sky::stretch(read.value(), sky::sky130_dims(1000, 1000, false), "sky130A");
  for (const auto& [name, text] : cells.cells) {
    INFO(name);
    if (name.starts_with("sr_polygon") || name == "seal_ring_corner") {
      CHECK(text.find("51200") == std::string::npos);
      CHECK(text.find("51210") == std::string::npos);
      CHECK(text.find("256000") == std::string::npos);
    }
    if (name == "seal_ring_slots_array") {
      CHECK(text.find("array 0 38 5000 0 0 430") != std::string::npos);
    }
  }
  // The real corner abstract: rect 895 345 25600 355 -> qwidth 50600.
  CHECK(cells.corner_abstract.find("rect 895 345 50600 355\n") != std::string::npos);
  CHECK(cells.corner_abstract.find("rect 145 1095 355 50600\n") != std::string::npos);
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The COLLAB-DIFF hand-oracle cases (tests/golden/COLLAB/cases/, oracles in
// each case's input/oracle.json) replayed through the side specifiers and
// the engine (openspec/changes/m10-diff-collab tasks 4.2-4.4, 10.1).

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "collab_fixture.hpp"
#include "hefesto/collab/cmd/sides.hpp"
#include "hefesto/pdk/sha256.hpp"

namespace collab = hefesto::collab;
namespace fs = std::filesystem;

namespace {

collab::Report replay(const std::string& id, collab::DiffOptions options = {}) {
  static hefesto::platform::LocalFileSystem local;
  const fs::path dir = fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/COLLAB/cases" / id / "input";
  auto a = collab::file_side(local, (dir / "a.mag").string(), "a");
  auto b = collab::file_side(local, (dir / "b.mag").string(), "b");
  REQUIRE(a.ok());
  REQUIRE(b.ok());
  auto r = collab::diff(a.value(), b.value(), options);
  REQUIRE(r.has_value());
  return *r;
}

}  // namespace

#define GOLDEN_TAGS "[cap:hefesto-collaboration-and-diff][req:Structural layout diff]"

TEST_CASE("COLLAB-DIFF-01 moved instance", GOLDEN_TAGS "[golden:COLLAB-DIFF-01]") {
  const auto r = replay("COLLAB-DIFF-01");
  const auto& cell = collab::test::only_cell(r);
  CHECK(cell.paint.empty());
  REQUIRE(cell.instances.size() == 1);
  CHECK(cell.instances[0].id == "inv_0");
  CHECK(cell.instances[0].change == collab::InstanceChange::moved);
  CHECK(cell.instances[0].to->transform == std::array<std::int64_t, 6>{1, 0, 100, 0, 1, 0});
}

TEST_CASE("COLLAB-DIFF-02 renamed instance", GOLDEN_TAGS "[golden:COLLAB-DIFF-02]") {
  const auto cell = collab::test::only_cell(replay("COLLAB-DIFF-02"));
  REQUIRE(cell.instances.size() == 1);
  CHECK(cell.instances[0].change == collab::InstanceChange::renamed);
  CHECK(cell.instances[0].from->id == "inv_0");
  CHECK(cell.instances[0].to->id == "inv_7");
}

TEST_CASE("COLLAB-DIFF-03 only timestamps differ", GOLDEN_TAGS "[golden:COLLAB-DIFF-03]") {
  CHECK_FALSE(replay("COLLAB-DIFF-03").has_layout_differences());
  collab::DiffOptions options;
  options.metadata = true;
  const auto r = replay("COLLAB-DIFF-03", options);
  CHECK_FALSE(r.has_layout_differences());
  CHECK(collab::test::only_cell(r).metadata.size() == 2);
}

TEST_CASE("COLLAB-DIFF-04 different magscale", GOLDEN_TAGS "[golden:COLLAB-DIFF-04]") {
  const auto r = replay("COLLAB-DIFF-04");
  CHECK(r.scale == collab::Grid{1, 2});
  CHECK(collab::test::only_cell(r).paint.empty());
}

TEST_CASE("COLLAB-DIFF-05 labels with multiplicity", GOLDEN_TAGS "[golden:COLLAB-DIFF-05]") {
  const auto cell = collab::test::only_cell(replay("COLLAB-DIFF-05"));
  REQUIRE(cell.labels.size() == 1);
  CHECK(cell.labels[0].change == collab::RecordChange::removed);
  CHECK(cell.labels[0].from->text == "VDD");
}

TEST_CASE("COLLAB-DIFF-06 port, property and element", GOLDEN_TAGS "[golden:COLLAB-DIFF-06]") {
  const auto cell = collab::test::only_cell(replay("COLLAB-DIFF-06"));
  REQUIRE(cell.labels.size() == 1);
  CHECK(cell.labels[0].change == collab::RecordChange::changed);
  REQUIRE(cell.properties.size() == 1);
  CHECK(cell.properties[0].change == collab::RecordChange::changed);
  REQUIRE(cell.elements.size() == 1);
  CHECK(cell.elements[0].change == collab::RecordChange::added);
}

TEST_CASE("COLLAB-DIFF-09 region order", "[cap:hefesto-collaboration-and-diff][req:Visual diff][golden:COLLAB-DIFF-09]") {
  const auto regions = collab::test::only_cell(replay("COLLAB-DIFF-09")).regions;
  REQUIRE(regions.size() == 3);
  CHECK(regions[0].box == collab::Box{0, 50, 10, 60});
  CHECK(regions[1].box == collab::Box{40, 50, 50, 60});
  CHECK(regions[2].box == collab::Box{0, 0, 10, 10});
}

TEST_CASE("COLLAB-DIFF-08 the JSON report has the same digest on every platform",
          GOLDEN_TAGS "[golden:COLLAB-DIFF-08]") {
  // Task 4.5: the report of COLLAB-DIFF-08 (scope hier) hashes to the same
  // SHA-256 on every CI leg (Linux x86_64, Linux aarch64, macOS arm64). The
  // side labels are fixed so that the report does not name the checkout.
  hefesto::platform::LocalFileSystem local;
  const fs::path dir = fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/COLLAB/cases/COLLAB-DIFF-08/input";
  auto a = collab::file_side(local, (dir / "a/top.mag").string(), "input/a/top.mag");
  auto b = collab::file_side(local, (dir / "b/top.mag").string(), "input/b/top.mag");
  REQUIRE(a.ok());
  REQUIRE(b.ok());
  collab::DiffOptions options;
  options.scope = collab::Scope::hier;
  const auto r = collab::diff(a.value(), b.value(), options);
  REQUIRE(r.has_value());
  hefesto::pdk::Sha256 sha;
  sha.update(collab::to_json(*r));
  CHECK(sha.finish_hex() == "5f9349c7a29d9669a18393b123ab885e2ef3e5c0076346a0d4f378ffe2c5906f");
}

TEST_CASE("COLLAB-DIFF-07 scope hier through file sides", GOLDEN_TAGS "[golden:COLLAB-DIFF-07]") {
  hefesto::platform::LocalFileSystem local;
  const fs::path dir = fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/COLLAB/cases/COLLAB-DIFF-07/input";
  auto a = collab::file_side(local, (dir / "a/top.mag").string(), "a/top.mag");
  auto b = collab::file_side(local, (dir / "b/top.mag").string(), "b/top.mag");
  REQUIRE(a.ok());
  REQUIRE(b.ok());
  collab::DiffOptions options;
  options.scope = collab::Scope::hier;
  const auto r = collab::diff(a.value(), b.value(), options);
  REQUIRE(r.has_value());
  REQUIRE(r->cells.size() == 3);
  CHECK(r->cells[0].name == "buf");
  CHECK(r->cells[0].status == collab::CellStatus::added);
  CHECK(r->cells[1].name == "inv");
  REQUIRE(r->cells[1].paint.size() == 1);
  CHECK(r->cells[1].paint[0].type == "metal1");
  CHECK(r->cells[1].paint[0].added == std::vector<collab::Box>{{0, 10, 10, 20}});
  CHECK(r->cells[1].paint[0].added_area2 == 200);
  CHECK(r->cells[2].name == "top");
  REQUIRE(r->cells[2].instances.size() == 1);
  CHECK(r->cells[2].instances[0].id == "buf_0");
  CHECK(r->cells[2].instances[0].change == collab::InstanceChange::added);
}

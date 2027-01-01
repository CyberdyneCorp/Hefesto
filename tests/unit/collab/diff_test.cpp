// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The diff engine (capability hefesto-collaboration-and-diff "Structural
// layout diff", "Visual diff" regions, "Diff and merge input limits";
// openspec/changes/m10-diff-collab tasks 4.1-4.5).

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "collab_fixture.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/regions/region.hpp"

namespace collab = hefesto::collab;
using collab::Box;
using collab::test::diff_texts;
using collab::test::mag;
using collab::test::only_cell;

#define DIFF_TAGS "[cap:hefesto-collaboration-and-diff][req:Structural layout diff]"

TEST_CASE("Paint XOR on one type", DIFF_TAGS "[golden:COLLAB-DIFF][golden:COLLAB-XOR-01]") {
  for (const bool compat : {true, false}) {
    collab::DiffOptions options;
    options.magic_compat = compat;
    const auto r = diff_texts(mag("<< metal1 >>\nrect 0 0 10 10\n"), mag("<< metal1 >>\nrect 5 0 15 10\n"), options);
    const auto& cell = only_cell(r);
    CHECK(cell.status == collab::CellStatus::changed);
    REQUIRE(cell.paint.size() == 1);
    CHECK(cell.paint[0].type == "metal1");
    CHECK(cell.paint[0].removed == std::vector<Box>{{0, 0, 5, 10}});
    CHECK(cell.paint[0].added == std::vector<Box>{{10, 0, 15, 10}});
    CHECK(cell.paint[0].added_area2 == 100);
    CHECK(cell.paint[0].removed_area2 == 100);
    CHECK(r.has_layout_differences());
  }
}

TEST_CASE("paint is compared geometrically, not as records", DIFF_TAGS) {
  // The same area written as one rectangle or as two.
  const auto r = diff_texts(mag("<< metal1 >>\nrect 0 0 10 10\n"),
                            mag("<< metal1 >>\nrect 0 0 10 5\nrect 0 5 10 10\nrect 2 2 4 4\n"));
  CHECK(only_cell(r).status == collab::CellStatus::same);
  CHECK_FALSE(r.has_layout_differences());
}

TEST_CASE("triangles are compared as whole records with exact areas", DIFF_TAGS "[golden:COLLAB-XOR-04]") {
  const auto r = diff_texts(mag("<< metal1 >>\ntri 0 0 3 3 nw\n"), mag("<< metal1 >>\ntri 0 0 3 3 se\n"));
  const auto& p = only_cell(r).paint.at(0);
  REQUIRE(p.removed_tris.size() == 1);
  REQUIRE(p.added_tris.size() == 1);
  CHECK(p.removed_tris[0].corner == collab::Corner::nw);
  CHECK(p.added_tris[0].corner == collab::Corner::se);
  CHECK(collab::half_text(p.added_area2) == "4.5");
  CHECK(collab::to_json(r).find("\"addedArea\": 4.5") != std::string::npos);
}

TEST_CASE("Moved instance", DIFF_TAGS "[golden:COLLAB-DIFF-01]") {
  const std::string use_a = "use inv inv_0\ntimestamp 5\ntransform 1 0 0 0 1 0\nbox 0 0 8 12\n";
  const std::string use_b = "use inv inv_0\ntimestamp 5\ntransform 1 0 10 0 1 0\nbox 0 0 8 12\n";
  const auto r = diff_texts(mag("<< metal1 >>\nrect 0 0 4 4\n" + use_a), mag("<< metal1 >>\nrect 0 0 4 4\n" + use_b));
  const auto& cell = only_cell(r);
  CHECK(cell.paint.empty());
  REQUIRE(cell.instances.size() == 1);
  CHECK(cell.instances[0].id == "inv_0");
  CHECK(cell.instances[0].change == collab::InstanceChange::moved);
  CHECK(cell.instances[0].to->transform[2] == 10);
  CHECK(collab::to_text(r) == "c: instance moved inv_0 transform 1 0 0 0 1 0 -> 1 0 10 0 1 0\n");
  // The old and new boxes are two regions, left to right.
  REQUIRE(cell.regions.size() == 2);
  CHECK(cell.regions[0].box == Box{0, 0, 8, 12});
  CHECK(cell.regions[1].box == Box{10, 0, 18, 12});
  CHECK(cell.regions[0].instances == 1);
}

TEST_CASE("Renamed instance", DIFF_TAGS "[golden:COLLAB-DIFF-02]") {
  const auto use = [](const std::string& id) {
    return "use inv " + id + "\ntransform 1 0 20 0 1 0\nbox 0 0 8 12\n";
  };
  const auto r = diff_texts(mag(use("inv_0")), mag(use("inv_7")));
  const auto& cell = only_cell(r);
  REQUIRE(cell.instances.size() == 1);
  CHECK(cell.instances[0].change == collab::InstanceChange::renamed);
  CHECK(cell.instances[0].from->id == "inv_0");
  CHECK(cell.instances[0].to->id == "inv_7");
  CHECK(collab::to_text(r) == "c: instance renamed inv_0 -> inv_7\n");
}

TEST_CASE("an ambiguous rename is a removal and an addition", DIFF_TAGS) {
  const auto use = [](const std::string& id) {
    return "use inv " + id + "\ntransform 1 0 20 0 1 0\nbox 0 0 8 12\n";
  };
  const auto r = diff_texts(mag(use("inv_0")), mag(use("inv_7") + use("inv_8")));
  const auto& cell = only_cell(r);
  REQUIRE(cell.instances.size() == 3);
  CHECK(cell.instances[0].change == collab::InstanceChange::removed);
  CHECK(cell.instances[1].change == collab::InstanceChange::added);
  CHECK(cell.instances[2].change == collab::InstanceChange::added);
}

TEST_CASE("transform, array and child changes of an instance", DIFF_TAGS) {
  const std::string a = "use inv inv_0\narray 0 1 10 0 0 0\ntransform 1 0 0 0 1 0\nbox 0 0 8 12\n";
  const std::string b = "use inv inv_0\narray 0 2 10 0 0 0\ntransform 0 1 0 -1 0 0\nbox 0 0 8 12\n";
  const auto cell = only_cell(diff_texts(mag(a), mag(b)));
  REQUIRE(cell.instances.size() == 2);
  CHECK(cell.instances[0].change == collab::InstanceChange::transformed);
  CHECK(cell.instances[1].change == collab::InstanceChange::array);
  const std::string c = "use buf inv_0\narray 0 1 10 0 0 0\ntransform 1 0 0 0 1 0\nbox 0 0 8 12\n";
  const auto child = only_cell(diff_texts(mag(a), mag(c)));
  REQUIRE(child.instances.size() == 2);
  CHECK(child.instances[0].change == collab::InstanceChange::removed);
  CHECK(child.instances[1].change == collab::InstanceChange::added);
}

TEST_CASE("Only timestamps differ", DIFF_TAGS "[golden:COLLAB-DIFF-03]") {
  const std::string use_a = "use inv inv_0\ntimestamp 5\ntransform 1 0 0 0 1 0\nbox 0 0 8 12\n";
  const std::string use_b = "use inv inv_0\ntimestamp 9\ntransform 1 0 0 0 1 0\nbox 0 0 8 14\n";
  const std::string a = mag(use_a, "tech tiny\ntimestamp 100\n");
  const std::string b = mag(use_b, "tech tiny\ntimestamp 200\n");
  const auto hidden = diff_texts(a, b);
  CHECK_FALSE(hidden.has_layout_differences());
  CHECK(only_cell(hidden).metadata.empty());
  CHECK(collab::to_text(hidden).empty());
  CHECK(collab::to_json(hidden).find("\"metadata\"") == std::string::npos);
  collab::DiffOptions options;
  options.metadata = true;
  const auto shown = diff_texts(a, b, options);
  CHECK_FALSE(shown.has_layout_differences());
  const auto& m = only_cell(shown).metadata;
  REQUIRE(m.size() == 3);
  CHECK(m[0].item == "timestamp");
  CHECK(m[1].item == "use inv_0 timestamp");
  CHECK(m[2].item == "use inv_0 box");
  CHECK(collab::to_text(shown) ==
        "c: metadata changed timestamp 100 -> 200\nc: metadata changed use inv_0 timestamp 5 -> 9\n"
        "c: metadata changed use inv_0 box 0 0 8 12 -> 0 0 8 14\n");
}

TEST_CASE("Areas DRC still has to check are metadata", DIFF_TAGS) {
  const std::string metal = "<< metal1 >>\nrect 0 0 4 4\n";
  const std::string a = mag("<< checkpaint >>\nrect 0 0 10 10\n" + metal);
  const std::string b = mag("<< checkpaint >>\nrect 5 0 15 20\n" + metal);
  for (const auto scope : {collab::Scope::cell, collab::Scope::hier, collab::Scope::flat}) {
    collab::DiffOptions options;
    options.scope = scope;
    const auto hidden = diff_texts(a, b, options);
    CHECK_FALSE(hidden.has_layout_differences());
    CHECK(only_cell(hidden).paint.empty());
    CHECK(only_cell(hidden).regions.empty());
    CHECK(collab::to_text(hidden).empty());
    options.metadata = true;
    const auto shown = diff_texts(a, b, options);
    CHECK_FALSE(shown.has_layout_differences());
    CHECK(collab::to_text(shown) ==
          "c: metadata changed checkpaint added 0 -> 150\nc: metadata changed checkpaint removed 50 -> 0\n");
  }
  // It does not hide a real change beside it.
  const auto real = diff_texts(a, mag("<< metal1 >>\nrect 0 0 4 5\n"));
  REQUIRE(only_cell(real).paint.size() == 1);
  CHECK(only_cell(real).paint[0].type == "metal1");
}

TEST_CASE("Different magscale", DIFF_TAGS "[golden:COLLAB-DIFF-04]") {
  const auto r = diff_texts(mag("<< metal1 >>\nrect 0 0 4 4\n", "tech tiny\nmagscale 1 2\ntimestamp 1\n"),
                            mag("<< metal1 >>\nrect 0 0 2 2\n", "tech tiny\ntimestamp 1\n"));
  CHECK(only_cell(r).paint.empty());
  CHECK_FALSE(r.has_layout_differences());
  CHECK(r.scale == collab::Grid{1, 2});
  // An offset is reported on the common grid; the text form gives lambda.
  const auto moved = diff_texts(mag("<< metal1 >>\nrect 0 0 4 4\n", "tech tiny\nmagscale 1 2\n"),
                                mag("<< metal1 >>\nrect 0 0 2 3\n", "tech tiny\n"));
  CHECK(only_cell(moved).paint.at(0).added == std::vector<Box>{{0, 4, 4, 6}});
  CHECK(collab::to_text(moved) == "c: paint added metal1 0 2 2 3\n");
}

TEST_CASE("lambda values are exact decimals or reduced fractions", DIFF_TAGS) {
  CHECK(collab::lambda_text(3, {1, 2}) == "1.5");
  CHECK(collab::lambda_text(-3, {1, 4}) == "-0.75");
  CHECK(collab::lambda_text(1, {1, 3}) == "1/3");
  CHECK(collab::lambda_text(6, {1, 3}) == "2");
  CHECK(collab::lambda_text(7, {2, 1}) == "14");
}

TEST_CASE("labels are matched with multiplicity", DIFF_TAGS "[golden:COLLAB-DIFF-05]") {
  const std::string label = "rlabel metal1 0 0 4 4 0 A\n";
  const auto r = diff_texts(mag("<< labels >>\n" + label + label), mag("<< labels >>\n" + label));
  const auto& cell = only_cell(r);
  REQUIRE(cell.labels.size() == 1);
  CHECK(cell.labels[0].change == collab::RecordChange::removed);
  CHECK(cell.labels[0].from->text == "A");
}

TEST_CASE("ports, properties and elements", DIFF_TAGS "[golden:COLLAB-DIFF-06]") {
  const std::string a = mag(
      "<< labels >>\nrlabel metal1 0 0 4 4 0 A\nport 1 nsew signal input\n<< properties >>\nstring K one\n");
  const std::string b = mag(
      "<< labels >>\nrlabel metal1 0 0 4 4 0 A\nport 1 nsew signal output\n"
      "<< elements >>\nrectangle e1 red 0 0 2 2\n<< properties >>\nstring K two\n");
  const auto cell = only_cell(diff_texts(a, b));
  REQUIRE(cell.labels.size() == 1);
  CHECK(cell.labels[0].change == collab::RecordChange::changed);
  CHECK(cell.labels[0].to->port_attrs == "nsew signal output");
  REQUIRE(cell.properties.size() == 1);
  CHECK(cell.properties[0].change == collab::RecordChange::changed);
  CHECK(*cell.properties[0].to == "string two");
  REQUIRE(cell.elements.size() == 1);
  CHECK(cell.elements[0].change == collab::RecordChange::added);
  CHECK(cell.elements[0].name == "e1");
}

TEST_CASE("a moved label is removed plus added; a moved port is changed", DIFF_TAGS) {
  const auto label = only_cell(diff_texts(mag("<< labels >>\nrlabel metal1 0 0 4 4 0 A\n"),
                                           mag("<< labels >>\nrlabel metal1 1 0 5 4 0 A\n")));
  CHECK(label.labels.size() == 2);
  const auto port =
      only_cell(diff_texts(mag("<< labels >>\nrlabel metal1 0 0 4 4 0 A\nport 1 nsew\n"),
                           mag("<< labels >>\nrlabel metal1 1 0 5 4 0 A\nport 1 nsew\n")));
  REQUIRE(port.labels.size() == 1);
  CHECK(port.labels[0].change == collab::RecordChange::changed);
}

TEST_CASE("Region order", "[cap:hefesto-collaboration-and-diff][req:Visual diff][golden:COLLAB-DIFF-09]") {
  const auto r = diff_texts(mag(""), mag("<< metal1 >>\nrect 0 0 10 10\nrect 40 50 50 60\nrect 0 50 10 60\n"));
  const auto& regions = only_cell(r).regions;
  REQUIRE(regions.size() == 3);
  CHECK(regions[0].box == Box{0, 50, 10, 60});
  CHECK(regions[1].box == Box{40, 50, 50, 60});
  CHECK(regions[2].box == Box{0, 0, 10, 10});
}

TEST_CASE("regions join touching edges and corners", "[cap:hefesto-collaboration-and-diff][req:Visual diff]") {
  const std::vector<Box> boxes{{0, 0, 10, 10}, {10, 10, 20, 20}, {30, 0, 40, 10}};
  bool truncated = false;
  const auto c = collab::regions::components(boxes, 10, truncated);
  REQUIRE(c.size() == 2);
  CHECK(c[0].box == Box{0, 0, 20, 20});
  CHECK(c[1].box == Box{30, 0, 40, 10});
  CHECK_FALSE(truncated);
}

TEST_CASE("canonical regions and boolean operations", DIFF_TAGS) {
  namespace rg = hefesto::collab::regions;
  const std::vector<Box> overlapping{{0, 0, 10, 10}, {5, 5, 15, 15}};
  const auto c = rg::canonical(overlapping);
  CHECK(c == std::vector<Box>{{0, 0, 10, 5}, {0, 5, 15, 10}, {5, 10, 15, 15}});
  std::int64_t area = 0;
  REQUIRE(rg::area(c, area));
  CHECK(area == 175);
  CHECK(rg::intersect(rg::canonical(std::vector<Box>{{0, 0, 10, 10}}), rg::canonical(std::vector<Box>{{5, 5, 15, 15}})) ==
        std::vector<Box>{{5, 5, 10, 10}});
  CHECK(rg::unite(rg::canonical(std::vector<Box>{{0, 0, 10, 10}}), rg::canonical(std::vector<Box>{{10, 0, 20, 10}})) ==
        std::vector<Box>{{0, 0, 20, 10}});
}

TEST_CASE("Too many changes",
          "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits][golden:COLLAB-DIFF-10]") {
  // 2^20 + 5 separate metal1 rectangles on one side only, at the real limit.
  constexpr std::size_t kCount = (std::size_t{1} << 20U) + 5;
  std::string body = "<< metal1 >>\n";
  body.reserve(kCount * 24);
  for (std::size_t i = 0; i < kCount; ++i) {
    body += "rect " + std::to_string(3 * i) + " 0 " + std::to_string(3 * i + 1) + " 1\n";
  }
  const auto r = diff_texts(mag(""), mag(body));
  const auto& cell = only_cell(r);
  REQUIRE(cell.paint.size() == 1);
  CHECK(cell.paint[0].added.size() == (std::size_t{1} << 20U));
  CHECK(cell.paint[0].added_area2 == static_cast<std::int64_t>(2 * kCount));  // the area is still exact
  CHECK(r.truncated);
  REQUIRE(collab::test::has_code(r, collab::codes::kLimitChanges));
  for (const auto& d : r.diagnostics) {
    if (d.code == collab::codes::kLimitChanges) {
      CHECK(d.text.find("COLLAB-LIMIT-002") != std::string::npos);
      CHECK(d.text.find("1048576") != std::string::npos);
    }
  }
}

TEST_CASE("the regions limit", "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits]") {
  for (const bool compat : {true, false}) {
    collab::DiffOptions options;
    options.magic_compat = compat;
    options.limits.regions = 2;
    const auto r = diff_texts(mag(""), mag("<< metal1 >>\nrect 0 0 1 1\nrect 5 0 6 1\nrect 10 0 11 1\n"), options);
    CHECK(only_cell(r).regions.size() == 2);
    CHECK(r.truncated);
    CHECK(collab::test::has_code(r, collab::codes::kLimitRegions));
  }
}

TEST_CASE("the JSON report has schema 1's key order and is byte-stable",
          DIFF_TAGS "[golden:COLLAB-DIFF-08]") {
  const auto r = diff_texts(mag("<< metal1 >>\nrect 0 0 10 10\n"), mag("<< metal1 >>\nrect 5 0 15 10\n"));
  const std::string expected = R"({
  "schema": 1,
  "scope": "cell",
  "scale": [1, 1],
  "a": "a",
  "b": "b",
  "truncated": false,
  "cells": [
    {
      "name": "c",
      "status": "changed",
      "paint": [
        {
          "type": "metal1",
          "added": [
            [10, 0, 15, 10]
          ],
          "removed": [
            [0, 0, 5, 10]
          ],
          "addedArea": 50,
          "removedArea": 50
        }
      ],
      "instances": [],
      "labels": [],
      "properties": [],
      "elements": [],
      "regions": [
        {
          "box": [0, 0, 5, 10],
          "paint": 1,
          "instances": 0
        },
        {
          "box": [10, 0, 15, 10],
          "paint": 1,
          "instances": 0
        }
      ]
    }
  ]
}
)";
  CHECK(collab::to_json(r) == expected);
  CHECK(collab::to_text(r) == "c: paint added metal1 10 0 15 10\nc: paint removed metal1 0 0 5 10\n");
}

namespace {

// A side whose children come from a map of cell name to text.
collab::Side tree_side(std::string top, std::map<std::string, std::string> cells) {
  collab::Side side = collab::test::text_side(top, cells.at(top));
  side.resolve = [cells](const std::string&, const collab::UseRec& use) -> std::optional<collab::SideCell> {
    const auto it = cells.find(use.child);
    if (it == cells.end()) {
      return std::nullopt;
    }
    return collab::SideCell{it->second, {}};
  };
  return side;
}

}  // namespace

TEST_CASE("scope hier compares every reachable cell by name", DIFF_TAGS "[golden:COLLAB-DIFF-07]") {
  const std::string top_a = mag("use mid mid_0\ntransform 1 0 0 0 1 0\nbox 0 0 4 4\n");
  const std::string top_b = mag("use mid mid_0\ntransform 1 0 0 0 1 0\nbox 0 0 4 4\n"
                                "use extra extra_0\ntransform 1 0 10 0 1 0\nbox 0 0 4 4\n");
  const std::string mid_a = mag("<< metal1 >>\nrect 0 0 4 4\n");
  const std::string mid_b = mag("<< metal1 >>\nrect 0 0 4 5\n");
  collab::DiffOptions options;
  options.scope = collab::Scope::hier;
  auto r = collab::diff(tree_side("top", {{"top", top_a}, {"mid", mid_a}}),
                        tree_side("top", {{"top", top_b}, {"mid", mid_b}, {"extra", mid_a}}), options);
  REQUIRE(r);
  REQUIRE(r->cells.size() == 3);
  CHECK(r->cells[0].name == "extra");
  CHECK(r->cells[0].status == collab::CellStatus::added);
  CHECK(r->cells[1].name == "mid");
  CHECK(r->cells[1].status == collab::CellStatus::changed);
  CHECK(r->cells[2].name == "top");
  CHECK(r->cells[2].instances.size() == 1);
  CHECK(collab::to_text(*r).starts_with("extra: cell added\nmid: paint added metal1 0 4 4 5\n"));
}

TEST_CASE("scope flat compares the flattened paint", DIFF_TAGS "[golden:COLLAB-XOR-03]") {
  const std::string child = mag("<< metal1 >>\nrect 0 0 4 4\n");
  const std::string top_a = mag("use inv inv_0\ntransform 1 0 0 0 1 0\nbox 0 0 4 4\n");
  const std::string top_b = mag("use inv inv_0\ntransform 1 0 2 0 1 0\nbox 0 0 4 4\n");
  collab::DiffOptions options;
  options.scope = collab::Scope::flat;
  auto r = collab::diff(tree_side("top", {{"top", top_a}, {"inv", child}}),
                        tree_side("top", {{"top", top_b}, {"inv", child}}), options);
  REQUIRE(r);
  const auto& cell = only_cell(*r);
  CHECK(cell.instances.empty());
  REQUIRE(cell.paint.size() == 1);
  CHECK(cell.paint[0].removed == std::vector<Box>{{0, 0, 2, 4}});
  CHECK(cell.paint[0].added == std::vector<Box>{{4, 0, 6, 4}});
  // Arrays and rotations flatten through every element.
  const std::string arrayed = mag("use inv inv_0\narray 0 1 10 0 0 0\ntransform 0 -1 0 1 0 0\nbox 0 0 4 4\n");
  auto rotated = collab::diff(tree_side("top", {{"top", top_a}, {"inv", child}}),
                              tree_side("top", {{"top", arrayed}, {"inv", child}}), options);
  REQUIRE(rotated);
  const auto& p = only_cell(*rotated).paint.at(0);
  std::int64_t added = 0;
  REQUIRE(collab::regions::area(p.added, added));
  CHECK(added == 32);  // two rotated 4x4 elements, both left of the original square
  std::int64_t removed = 0;
  REQUIRE(collab::regions::area(p.removed, removed));
  CHECK(removed == 16);
}

TEST_CASE("the hier cell limit", "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits]") {
  for (const bool compat : {true, false}) {
    const std::string top = mag("use a a_0\ntransform 1 0 0 0 1 0\nbox 0 0 4 4\n"
                                "use b b_0\ntransform 1 0 0 0 1 0\nbox 0 0 4 4\n");
    const std::map<std::string, std::string> cells{{"top", top}, {"a", mag("")}, {"b", mag("")}};
    collab::DiffOptions options;
    options.scope = collab::Scope::hier;
    options.magic_compat = compat;
    options.limits.hier_cells = 2;
    auto r = collab::diff(tree_side("top", cells), tree_side("top", cells), options);
    REQUIRE(r);
    CHECK(r->cells.size() == 2);
    CHECK(r->truncated);
    CHECK(collab::test::has_code(*r, collab::codes::kLimitCells));
  }
}

TEST_CASE("an empty side lists everything as added", DIFF_TAGS "[golden:COLLAB-DIFF-11]") {
  auto r = collab::diff(collab::Side{"/dev/null", "c", {}, true, {}},
                        collab::test::text_side("c", mag("<< metal1 >>\nrect 0 0 1 1\n")), {});
  REQUIRE(r);
  CHECK(collab::to_text(*r) == "c: paint added metal1 0 0 1 1\n");
}

TEST_CASE("cancelling stops the diff", DIFF_TAGS) {
  auto r = collab::diff(collab::test::text_side("c", mag("")), collab::test::text_side("c", mag("")), {},
                        [] { return true; });
  CHECK_FALSE(r.has_value());
}

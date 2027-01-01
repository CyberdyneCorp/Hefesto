// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The three-way merge (capability hefesto-collaboration-and-diff
// "Git-friendly workflow", merge helper; Q-COLLAB-9..13;
// openspec/changes/m10-diff-collab tasks 5.2-5.4): per-plane paint, keyed
// records, metadata, technology checks, the common grid and the result
// writer, on the COLLAB-MRG hand oracles and on hand-written cells.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "collab_fixture.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/collab/regions/region.hpp"
#include "hefesto/tech/loader.hpp"

namespace collab = hefesto::collab;
namespace fs = std::filesystem;
using collab::Box;

namespace {

#define MERGE_TAGS "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow]"

const fs::path kCases = fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/COLLAB/cases";

std::shared_ptr<const hefesto::tech::Technology> load_tech(const fs::path& file) {
  hefesto::platform::LocalFileSystem local;
  hefesto::diag::CollectingSink sink;
  auto loaded = hefesto::tech::load_technology(local, file, hefesto::tech::LoadOptions{}, sink);
  REQUIRE(loaded.ok());
  return loaded.value();
}

const hefesto::tech::Technology& drctest() {
  static const auto tech = load_tech(kCases / "COLLAB-MRG-01/input/drctest.tech");
  return *tech;
}

std::string input(const std::string& id, const std::string& name) {
  return collab::test::slurp(kCases / id / "input" / name);
}

collab::MergeResult merge_texts(const std::string& base, const std::string& ours, const std::string& theirs,
                                const hefesto::tech::Technology* tech = &drctest(), bool magic_compat = true) {
  collab::MergeOptions options;
  options.cell = "top";
  options.magic_compat = magic_compat;
  auto r = collab::merge3(base, ours, theirs, tech, options);
  REQUIRE(r.ok());
  return r.value();
}

collab::MergeResult merge_case(const std::string& id) {
  return merge_texts(input(id, "base.mag"), input(id, "ours.mag"), input(id, "theirs.mag"));
}

collab::Snapshot read(const std::string& text) {
  auto r = collab::read_snapshot(text, collab::ReadOptions{});
  REQUIRE_FALSE(r.snapshot.partial);
  return r.snapshot;
}

std::vector<Box> paint(const collab::Snapshot& s, const std::string& type) {
  const auto it = s.paint.find(type);
  return it == s.paint.end() ? std::vector<Box>{} : it->second.rects;
}

std::vector<Box> canonical(std::vector<Box> boxes) {
  return collab::regions::canonical(boxes);
}

std::string dt(const std::string& body, const std::string& stamp = "1700000000") {
  return "magic\ntech drctest\ntimestamp " + stamp + "\n" + body + "<< end >>\n";
}

}  // namespace

TEST_CASE("Automatic merge", MERGE_TAGS "[golden:COLLAB-MRG-01]") {
  // Scenario "Automatic merge": disjoint metal1 on both branches.
  for (const bool compat : {true, false}) {
    const auto r = merge_texts(input("COLLAB-MRG-01", "base.mag"), input("COLLAB-MRG-01", "ours.mag"),
                               input("COLLAB-MRG-01", "theirs.mag"), &drctest(), compat);
    CHECK(r.conflicts.empty());
    CHECK(paint(read(r.text), "metal1") == canonical({{0, 20, 30, 30}, {0, 0, 10, 10}, {20, 0, 30, 10}}));
  }
}

TEST_CASE("Same-plane conflict across types", MERGE_TAGS "[golden:COLLAB-MRG-02]") {
  const auto r = merge_case("COLLAB-MRG-02");
  REQUIRE(r.conflicts.size() == 1);
  const collab::Conflict& c = r.conflicts[0];
  CHECK(c.kind == "paint");
  CHECK(c.where == "active");
  CHECK(c.box == Box{5, 0, 10, 10});
  CHECK(c.ours.paint.at("ndiffusion") == std::vector<Box>{{5, 0, 10, 10}});
  CHECK(c.theirs.paint.at("pdiffusion") == std::vector<Box>{{5, 0, 10, 10}});
  CHECK(c.base.paint.empty());
  const auto merged = read(r.text);
  CHECK(paint(merged, "ndiffusion") == std::vector<Box>{{0, 0, 10, 10}});
  CHECK(paint(merged, "pdiffusion") == std::vector<Box>{{10, 0, 15, 10}});
}

TEST_CASE("Touching edits merge", MERGE_TAGS "[golden:COLLAB-MRG-03]") {
  const auto r = merge_case("COLLAB-MRG-03");
  CHECK(r.conflicts.empty());
  CHECK(r.text.find("<< metal1 >>\nrect 0 0 20 10\n") != std::string::npos);
}

TEST_CASE("Timestamps never conflict", MERGE_TAGS "[golden:COLLAB-MRG-04]") {
  const auto r = merge_case("COLLAB-MRG-04");
  CHECK(r.conflicts.empty());
  CHECK(read(r.text).timestamp == 1700000200);
  CHECK(r.text.find("timestamp 1700000200\n") != std::string::npos);
}

TEST_CASE("an instance moved differently on both sides conflicts", MERGE_TAGS "[golden:COLLAB-MRG-05]") {
  const auto r = merge_case("COLLAB-MRG-05");
  REQUIRE(r.conflicts.size() == 1);
  CHECK(r.conflicts[0].kind == "instance");
  CHECK(r.conflicts[0].where == "inv_0");
  REQUIRE(r.conflicts[0].ours.record);
  CHECK(r.conflicts[0].ours.record->find("transform 1 0 100 0 1 0") != std::string::npos);
  CHECK(r.conflicts[0].box == Box{100, 0, 240, 100});
  const auto merged = read(r.text);
  REQUIRE(merged.uses.size() == 1);
  CHECK(merged.uses[0].transform == std::array<std::int64_t, 6>{1, 0, 100, 0, 1, 0});
}

TEST_CASE("a label removed on one side and changed on the other conflicts", MERGE_TAGS "[golden:COLLAB-MRG-06]") {
  const auto r = merge_case("COLLAB-MRG-06");
  REQUIRE(r.conflicts.size() == 1);
  CHECK(r.conflicts[0].kind == "label");
  CHECK(r.conflicts[0].where == "A metal1 0 0 10 10");
  CHECK_FALSE(r.conflicts[0].ours.record.has_value());
  CHECK(r.conflicts[0].theirs.record == std::optional<std::string>{"rlabel metal1 0 0 10 10 3 A"});
  CHECK(read(r.text).labels.empty());
}

TEST_CASE("different tech lines merge nothing", MERGE_TAGS "[golden:COLLAB-MRG-07]") {
  const std::string ours = input("COLLAB-MRG-07", "ours.mag");
  const auto r = merge_case("COLLAB-MRG-07");
  CHECK(r.text == ours);
  REQUIRE(r.conflicts.size() == 1);
  CHECK(r.conflicts[0].kind == "technology");
  CHECK(r.conflicts[0].theirs.record == std::optional<std::string>{"scmos"});
}

TEST_CASE("no technology merges nothing", MERGE_TAGS "[golden:COLLAB-MRG-08]") {
  const std::string ours = input("COLLAB-MRG-08", "ours.mag");
  const auto r = merge_texts(input("COLLAB-MRG-08", "base.mag"), ours, input("COLLAB-MRG-08", "theirs.mag"), nullptr);
  CHECK(r.text == ours);
  REQUIRE(r.conflicts.size() == 1);
  CHECK(r.conflicts[0].kind == "no-technology");
  CHECK(r.conflicts[0].where == "drctest");
}

TEST_CASE("a technology that is not the files' merges nothing", MERGE_TAGS) {
  const auto tiny = collab::test::tiny_tech();
  const std::string ours = dt("<< metal1 >>\nrect 0 0 10 10\n");
  const auto r = merge_texts(dt(""), ours, dt(""), tiny.get());
  CHECK(r.text == ours);
  REQUIRE(r.conflicts.size() == 1);
  CHECK(r.conflicts[0].kind == "technology");
  CHECK(r.conflicts[0].where == "tiny");
}

TEST_CASE("sides with different magscale merge on the common grid",
          MERGE_TAGS "[req:Structural layout diff][golden:COLLAB-MRG-09]") {
  const auto r = merge_case("COLLAB-MRG-09");
  CHECK(r.conflicts.empty());
  CHECK(r.scale == collab::Grid{1, 2});
  const auto merged = read(r.text);
  CHECK(merged.grid == collab::Grid{1, 2});
  CHECK(paint(merged, "metal1") == canonical({{0, 0, 20, 20}, {41, 0, 61, 20}, {0, 40, 20, 60}}));
}

TEST_CASE("a merge with one side unchanged gives the other side's bytes", MERGE_TAGS "[golden:COLLAB-MRG-10]") {
  const auto r = merge_case("COLLAB-MRG-10");
  CHECK(r.conflicts.empty());
  CHECK(r.text == input("COLLAB-MRG-10", "theirs.mag"));
}

TEST_CASE("an unchanged side reproduces Magic-written cells byte for byte", MERGE_TAGS) {
  // Task 5.4: every Magic-written cell of the golden areas (`expected/`,
  // captured from Magic 8.3.694 in CI) whose case stages its technology:
  // merged against an empty cell that the other side kept, the result is
  // the Magic-written bytes, whichever side changed. The two TECH paint
  // dumps paint a stackable contact over its own residues; Hefesto's
  // `load` and `save` do not reproduce them either (a cell writer
  // difference, listed on the round PR), so they are left out here.
  const std::vector<std::string> writer_differences = {"TECH-G20", "TECH-G28"};
  std::size_t compared = 0;
  for (const auto& e : fs::recursive_directory_iterator(fs::path{HEFESTO_SOURCE_DIR} / "tests/golden")) {
    const fs::path& file = e.path();
    if (file.extension() != ".mag" || file.parent_path().filename() != "expected") {
      continue;
    }
    const std::string text = collab::test::slurp(file);
    const auto snapshot = collab::read_snapshot(text, collab::ReadOptions{});
    const fs::path tech_file = file.parent_path().parent_path() / "input" / (snapshot.snapshot.tech + ".tech");
    if (snapshot.snapshot.partial || snapshot.snapshot.tech.empty() || !fs::exists(tech_file)) {
      continue;
    }
    const std::string case_id = file.parent_path().parent_path().filename().string();
    if (std::find(writer_differences.begin(), writer_differences.end(), case_id) != writer_differences.end()) {
      continue;
    }
    INFO(file.string());
    const auto tech = load_tech(tech_file);
    const std::string empty = "magic\ntech " + snapshot.snapshot.tech + "\ntimestamp " +
                              std::to_string(snapshot.snapshot.timestamp) + "\n<< end >>\n";
    CHECK(merge_texts(empty, empty, text, tech.get()).text == text);
    CHECK(merge_texts(empty, text, empty, tech.get()).text == text);
    CHECK(merge_texts(text, text, text, tech.get()).text == text);
    ++compared;
  }
  CHECK(compared > 100);
}

TEST_CASE("a contact merges through every plane it occupies", MERGE_TAGS) {
  // m1c has images on metal1 and metal2: theirs' metal2 inside ours' new
  // contact conflicts on metal2; theirs' metal1 elsewhere is applied.
  const auto r = merge_texts(dt(""), dt("<< m1contact >>\nrect 0 0 10 10\n"),
                             dt("<< metal2 >>\nrect 5 0 15 10\n<< metal1 >>\nrect 30 0 40 10\n"));
  REQUIRE(r.conflicts.size() == 1);
  CHECK(r.conflicts[0].where == "metal2");
  CHECK(r.conflicts[0].box == Box{5, 0, 10, 10});
  const auto merged = read(r.text);
  CHECK(paint(merged, "m1contact") == std::vector<Box>{{0, 0, 10, 10}});
  CHECK(paint(merged, "metal2") == std::vector<Box>{{10, 0, 15, 10}});
  CHECK(paint(merged, "metal1") == std::vector<Box>{{30, 0, 40, 10}});
}

TEST_CASE("identical changes on both sides do not conflict", MERGE_TAGS) {
  const std::string both = dt("<< metal1 >>\nrect 0 0 10 10\n<< labels >>\nrlabel metal1 0 0 10 10 0 A\n");
  const auto r = merge_texts(dt(""), both, both);
  CHECK(r.conflicts.empty());
  CHECK(r.text == both);
}

TEST_CASE("an edit on one plane does not conflict with an edit on another", MERGE_TAGS) {
  const auto r = merge_texts(dt(""), dt("<< metal1 >>\nrect 0 0 10 10\n"), dt("<< metal2 >>\nrect 0 0 10 10\n"));
  CHECK(r.conflicts.empty());
  const auto merged = read(r.text);
  CHECK(paint(merged, "metal1") == std::vector<Box>{{0, 0, 10, 10}});
  CHECK(paint(merged, "metal2") == std::vector<Box>{{0, 0, 10, 10}});
}

TEST_CASE("erasing paint on one side merges with painting elsewhere", MERGE_TAGS) {
  const auto r = merge_texts(dt("<< metal1 >>\nrect 0 0 40 10\n"), dt("<< metal1 >>\nrect 0 0 20 10\n"),
                             dt("<< metal1 >>\nrect 0 0 40 10\nrect 0 20 10 30\n"));
  CHECK(r.conflicts.empty());
  CHECK(paint(read(r.text), "metal1") == canonical({{0, 0, 20, 10}, {0, 20, 10, 30}}));
}

TEST_CASE("triangles merge as whole records", MERGE_TAGS) {
  const auto r = merge_texts(dt(""), dt("<< metal1 >>\ntri 0 0 10 10 nw\n"), dt("<< metal1 >>\ntri 20 0 30 10 se\n"));
  CHECK(r.conflicts.empty());
  const auto merged = read(r.text);
  REQUIRE(merged.paint.at("metal1").tris.size() == 2);
}

TEST_CASE("properties and elements merge by name", MERGE_TAGS) {
  const std::string base = dt("<< properties >>\nstring a 1\nstring b 1\n");
  const auto r = merge_texts(base, dt("<< properties >>\nstring a 2\nstring b 1\nstring c 1\n"),
                             dt("<< properties >>\nstring a 3\nstring b 4\n"));
  REQUIRE(r.conflicts.size() == 1);
  CHECK(r.conflicts[0].kind == "property");
  CHECK(r.conflicts[0].where == "a");
  CHECK(r.conflicts[0].ours.record == std::optional<std::string>{"string a 2"});
  const auto merged = read(r.text);
  CHECK(merged.properties.at("a").value == "2");
  CHECK(merged.properties.at("b").value == "4");
  CHECK(merged.properties.at("c").value == "1");
}

TEST_CASE("a port changed differently on both sides conflicts", MERGE_TAGS) {
  const std::string label = "<< labels >>\nrlabel metal1 0 0 10 10 0 A\nport 1 nsew signal ";
  const auto r = merge_texts(dt(label + "input\n"), dt(label + "output\n"), dt(label + "inout\n"));
  REQUIRE(r.conflicts.size() == 1);
  CHECK(r.conflicts[0].kind == "port");
  CHECK(r.conflicts[0].where == "A 1");
  CHECK(read(r.text).labels.at(0).port_attrs == "nsew signal output");
}

TEST_CASE("use metadata follows the newer child", MERGE_TAGS) {
  // Q-COLLAB-11: a use block takes the timestamp and box of the side with
  // the larger child timestamp; the path from the side that changed it.
  const std::string use = "use inv inv_0";
  const auto block = [&](const std::string& path, const std::string& stamp, const std::string& box) {
    return dt(use + path + "\ntimestamp " + stamp + "\ntransform 1 0 0 0 1 0\nbox " + box + "\n");
  };
  const auto r = merge_texts(block("", "10", "0 0 10 10"), block(" lib", "20", "0 0 20 20"),
                             block("", "30", "0 0 30 30"));
  CHECK(r.conflicts.empty());
  const auto merged = read(r.text);
  REQUIRE(merged.uses.size() == 1);
  CHECK(merged.uses[0].box == Box{0, 0, 30, 30});
  CHECK(merged.uses[0].timestamp == 30);
  CHECK(merged.uses[0].path == "lib");
}

TEST_CASE("areas DRC still has to check never conflict", MERGE_TAGS) {
  // Q-COLLAB-30. Only triangles, which are whole records, could disagree.
  const std::string base = dt("<< checkpaint >>\nrect 40 0 50 10\n");
  const std::string ours = dt("<< checkpaint >>\ntri 0 0 10 10 s\nrect 40 0 50 10\n<< metal1 >>\nrect 60 0 70 10\n");
  const std::string theirs = dt("<< checkpaint >>\nrect 0 0 5 5\nrect 20 0 30 10\n");
  const auto r = merge_texts(base, ours, theirs);
  CHECK(r.conflicts.empty());
  const auto merged = read(r.text);
  CHECK(merged.paint.contains("metal1"));
  const auto other = merge_texts(base, theirs, ours);
  CHECK(other.conflicts.empty());
  for (const auto& text : {r.text, other.text}) {
    const auto check = read(text).paint.at("checkpaint");
    INFO(text);
    CHECK(std::count(check.rects.begin(), check.rects.end(), Box{20, 0, 30, 10}) == 1);  // theirs' mark
    CHECK(std::count(check.rects.begin(), check.rects.end(), Box{40, 0, 50, 10}) == 0);  // theirs cleared it
    CHECK(check.rects.size() + check.tris.size() > 1);                                   // ours' mark too
  }
}

TEST_CASE("a side that cannot be read completely merges nothing", MERGE_TAGS) {
  for (const bool compat : {true, false}) {
    collab::MergeOptions options;
    options.magic_compat = compat;
    const auto r = collab::merge3(dt(""), "magic\ntech drctest\n<< metal1 >>\nrect 0 0\n<< end >>\n", dt(""),
                                  &drctest(), options);
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == collab::codes::kMergeRead);
  }
}

TEST_CASE("a side past the rectangle limit merges nothing",
          "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits]") {
  for (const bool compat : {true, false}) {
    collab::MergeOptions options;
    options.magic_compat = compat;
    options.limits.rects_per_cell = 2;
    const std::string big = dt("<< metal1 >>\nrect 0 0 1 1\nrect 2 0 3 1\nrect 4 0 5 1\n");
    const auto r = collab::merge3(dt(""), big, dt(""), &drctest(), options);
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == collab::codes::kMergeRead);
    CHECK(r.error().text.find("limit COLLAB-LIMIT-001, rectangles per side per cell, 2") != std::string::npos);
  }
}

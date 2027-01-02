// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Resolving conflicts by hand (capability hefesto-collaboration-and-diff
// "Document sync", two-way resolution, and "Git-friendly workflow"; task
// 8.4 and the core of 11.6; openspec/changes/m10-diff-collab design D10):
// choices over the regions of two versions, and over a merge's sidecar.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "collab_fixture.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/collab/merge/resolve.hpp"
#include "hefesto/collab/merge/sidecar.hpp"

namespace collab = hefesto::collab;
using collab::Box;
using collab::Take;
using collab::test::diff_texts;
using collab::test::mag;
using collab::test::only_cell;

#define SYNC_TAGS "[cap:hefesto-collaboration-and-diff][req:Document sync]"
#define MERGE_TAGS "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow]"

namespace {

const hefesto::tech::Technology* tiny() {
  static const auto tech = collab::test::tiny_tech();
  return tech.get();
}

collab::MergeOptions options() {
  collab::MergeOptions o;
  o.cell = "c";
  return o;
}

collab::Resolution versions(const std::string& mine, const std::string& theirs) {
  auto r = collab::resolve_versions(mine, theirs, tiny(), options());
  if (!r.ok()) {
    FAIL(r.error().text);
  }
  return std::move(r).value();
}

/// The merge of three texts and its resolution, through the sidecar's JSON.
struct Merged {
  collab::MergeResult merge;
  collab::Resolution resolution;
};

Merged merged(const std::string& base, const std::string& ours, const std::string& theirs) {
  auto m = collab::merge3(base, ours, theirs, tiny(), options());
  REQUIRE(m.ok());
  const auto json = collab::to_sidecar_json({"c", m.value().scale, m.value().conflicts});
  const auto sidecar = collab::parse_sidecar(json, collab::Limits{});
  REQUIRE(sidecar.ok());
  CHECK(sidecar.value().conflicts == m.value().conflicts);
  auto r = collab::resolve_sidecar(m.value().text, sidecar.value(), std::nullopt, tiny(), options());
  if (!r.ok()) {
    FAIL(r.error().text);
  }
  return Merged{std::move(m).value(), std::move(r).value()};
}

std::string resolved(const collab::Resolution& r, const std::vector<Take>& takes) {
  auto text = r.result(takes);
  if (!text.ok()) {
    FAIL(text.error().text);
  }
  return std::move(text).value();
}

bool same_layout(const std::string& a, const std::string& b) {
  return !diff_texts(a, b).has_layout_differences();
}

std::string use(const std::string& id, int x, int y) {
  return "use leaf " + id + "\ntransform 1 0 " + std::to_string(x) + " 0 1 " + std::to_string(y) + "\nbox 0 0 4 4\n";
}

}  // namespace

TEST_CASE("each difference region takes the side chosen for it", SYNC_TAGS) {
  const std::string mine = mag("<< metal1 >>\nrect 0 0 10 10\nrect 0 50 10 60\n");
  const std::string theirs = mag("<< metal1 >>\nrect 0 0 10 10\nrect 40 50 50 60\n");
  const auto r = versions(mine, theirs);
  REQUIRE(r.choices().size() == 2);  // reading order
  CHECK(r.choices()[0].kind == "region");
  CHECK(r.choices()[0].box == Box{0, 50, 10, 60});
  CHECK(r.choices()[0].changes == std::vector<std::string>{"metal1 only in mine"});
  CHECK(r.choices()[1].changes == std::vector<std::string>{"metal1 only in theirs"});
  CHECK(resolved(r, {Take::mine, Take::mine}) == mine);
  CHECK(resolved(r, {Take::theirs, Take::theirs}) == theirs);
  CHECK(same_layout(resolved(r, {Take::mine, Take::theirs}),
                    mag("<< metal1 >>\nrect 0 0 10 10\nrect 0 50 10 60\nrect 40 50 50 60\n")));
  CHECK(same_layout(resolved(r, {Take::theirs, Take::mine}), mag("<< metal1 >>\nrect 0 0 10 10\n")));
}

TEST_CASE("nothing is given while a choice is open", SYNC_TAGS) {
  const auto r = versions(mag("<< metal1 >>\nrect 0 0 10 10\n"), mag("<< metal2 >>\nrect 0 0 10 10\n"));
  REQUIRE(r.choices().size() == 1);
  CHECK(r.choices()[0].changes == std::vector<std::string>{"metal1 only in mine", "metal2 only in theirs"});
  for (const std::vector<Take>& takes : {std::vector<Take>{Take::undecided}, std::vector<Take>{}}) {
    CHECK(r.result(takes).error().code == collab::codes::kMergeUnresolved);
  }
}

TEST_CASE("regions that share a moved instance are one choice", SYNC_TAGS) {
  const std::string paint_mine = "<< metal1 >>\nrect 0 0 4 4\n";
  const std::string mine = mag(paint_mine + use("a", 0, 0) + use("b", 200, 0));
  const std::string theirs = mag(use("a", 100, 0) + use("b", 200, 0));
  const auto r = versions(mine, theirs);
  REQUIRE(r.choices().size() == 1);
  CHECK(r.choices()[0].regions == std::vector<std::size_t>{0, 1});
  CHECK(r.choices()[0].box == Box{0, 0, 104, 4});
  CHECK(r.choices()[0].changes == std::vector<std::string>{"metal1 only in mine", "a moved"});
  CHECK(resolved(r, {Take::theirs}) == theirs);
}

TEST_CASE("instances, labels, properties and elements follow their choice", SYNC_TAGS) {
  const std::string mine = mag(use("a", 0, 0) + use("gone", 50, 0) +
                               "<< labels >>\nrlabel metal1 0 0 4 4 0 X\nrlabel metal1 9 9 9 9 0 M\n" +
                               "<< properties >>\nstring k one\nstring same s\n");
  const std::string theirs = mag(use("a", 0, 0) + use("new", 90, 0) +
                                 "<< labels >>\nrlabel metal1 0 0 4 4 1 X\n<< properties >>\nstring k two\nstring same s\n");
  const auto r = versions(mine, theirs);
  std::vector<std::string> what;
  for (const collab::Choice& c : r.choices()) {
    what.push_back(c.kind + ": " + c.changes.front());
  }
  CHECK(what == std::vector<std::string>{"region: gone only in mine", "region: new only in theirs",
                                         "label: M only in mine", "label: X differs", "property: k differs"});
  // Every combination differs from each side in exactly the choices taken
  // from the other one.
  for (unsigned mask = 0; mask < 32; ++mask) {
    std::vector<Take> takes;
    std::size_t taken = 0;
    for (unsigned i = 0; i < 5; ++i) {
      takes.push_back(((mask >> i) & 1U) != 0 ? Take::theirs : Take::mine);
      taken += (mask >> i) & 1U;
    }
    const auto left = versions(mine, resolved(r, takes)).choices().size();
    CHECK(left == taken);
  }
}

TEST_CASE("random versions: every mix of choices lies between the two", SYNC_TAGS) {
  std::mt19937 rng(20261231);
  const auto random_cell = [&rng](unsigned shared) {
    std::mt19937 base(shared);
    std::string body;
    for (const char* type : {"metal1", "metal2", "polysilicon"}) {
      body += std::string{"<< "} + type + " >>\n";
      for (int i = 0; i < 8; ++i) {
        std::mt19937& from = i < 5 ? base : rng;
        const int x = static_cast<int>(from() % 60) * 2;
        const int y = static_cast<int>(from() % 60) * 2;
        body += "rect " + std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(x + 2 + static_cast<int>(from() % 12)) +
                " " + std::to_string(y + 2 + static_cast<int>(from() % 12)) + "\n";
      }
    }
    return mag(body);
  };
  for (unsigned round = 0; round < 40; ++round) {
    const std::string mine = random_cell(round);
    const std::string theirs = random_cell(round);
    const auto r = versions(mine, theirs);
    std::vector<Take> takes;
    std::size_t taken = 0;
    for (std::size_t i = 0; i < r.choices().size(); ++i) {
      takes.push_back(rng() % 2 == 0 ? Take::mine : Take::theirs);
      taken += takes.back() == Take::theirs ? 1U : 0U;
    }
    const std::string mixed = resolved(r, takes);
    INFO("round " << round);
    CHECK(versions(mine, mixed).choices().size() == taken);
    CHECK(versions(mixed, theirs).choices().size() == r.choices().size() - taken);
  }
}

TEST_CASE("versions on different grids meet on the common one", SYNC_TAGS) {
  const std::string mine = mag("<< metal1 >>\nrect 0 0 10 10\n");
  const std::string theirs = mag("<< metal1 >>\nrect 0 0 20 20\nrect 40 0 41 2\n", "tech tiny\nmagscale 1 2\ntimestamp 100\n");
  const auto r = versions(mine, theirs);
  REQUIRE(r.choices().size() == 1);
  CHECK(r.scale() == collab::Grid{1, 2});
  CHECK(r.choices()[0].box == Box{40, 0, 41, 2});
  CHECK(resolved(r, {Take::theirs}) == theirs);
}

TEST_CASE("versions that cannot be mixed are one choice for the cell", SYNC_TAGS) {
  const std::string mine = mag("<< metal1 >>\nrect 0 0 10 10\n");
  const std::string other = mag("<< metal1 >>\nrect 0 0 1 1\nrect 9 9 10 10\n", "tech other\n");
  const auto r = versions(mine, other);
  REQUIRE(r.choices().size() == 1);
  CHECK(r.choices()[0].kind == "technology");
  CHECK(resolved(r, {Take::mine}) == mine);
  CHECK(resolved(r, {Take::theirs}) == other);

  const auto none = collab::resolve_versions(mine, mag("<< metal1 >>\nrect 0 0 1 1\n"), nullptr, options());
  REQUIRE(none.ok());
  REQUIRE(none.value().choices().size() == 1);
  CHECK(none.value().choices()[0].kind == "no-technology");
  CHECK(collab::resolve_versions(mine, "magic\ntech tiny\n<< metal1 >>\nrect 0 0\n", tiny(), options()).error().code ==
        collab::codes::kMergeRead);
}

TEST_CASE("too many difference regions are not resolved",
          "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits]") {
  auto o = options();
  o.limits.regions = 1;
  const auto r = collab::resolve_versions(mag(""), mag("<< metal1 >>\nrect 0 0 1 1\nrect 9 9 10 10\n"), tiny(), o);
  CHECK(r.error().code == collab::codes::kLimitRegions);
}

TEST_CASE("a paint conflict takes theirs inside its region only", MERGE_TAGS) {
  // Ours and theirs both draw on the active plane; they overlap in (5,0)-(10,10).
  const std::string base = mag("");
  const std::string ours = mag("<< ndiffusion >>\nrect 0 0 10 10\n");
  const std::string theirs = mag("<< polysilicon >>\nrect 5 0 15 10\n");
  const auto m = merged(base, ours, theirs);
  REQUIRE(m.resolution.choices().size() == 1);
  const collab::Choice& c = m.resolution.choices()[0];
  CHECK(c.kind == "paint");
  CHECK(c.where == "active");
  CHECK(c.box == Box{5, 0, 10, 10});
  CHECK(c.changes == std::vector<std::string>{"ndiffusion only in mine", "polysilicon only in theirs"});
  CHECK(resolved(m.resolution, {Take::mine}) == m.merge.text);
  CHECK(same_layout(resolved(m.resolution, {Take::theirs}),
                    mag("<< ndiffusion >>\nrect 0 0 5 10\n<< polysilicon >>\nrect 5 0 15 10\n")));
}

TEST_CASE("a conflict's region is not its box", MERGE_TAGS) {
  // The conflict is an L; ours alone changed the corner its box also covers.
  const std::string ours = mag("<< ndiffusion >>\nrect 0 0 10 10\n");
  const std::string theirs = mag("<< polysilicon >>\nrect 0 0 10 4\nrect 0 0 4 10\n");
  const auto m = merged(mag(""), ours, theirs);
  REQUIRE(m.resolution.choices().size() == 1);
  CHECK(m.resolution.choices()[0].box == Box{0, 0, 10, 10});
  CHECK(same_layout(resolved(m.resolution, {Take::theirs}),
                    mag("<< ndiffusion >>\nrect 4 4 10 10\n<< polysilicon >>\nrect 0 0 10 4\nrect 0 0 4 10\n")));
}

TEST_CASE("record conflicts take theirs' record from the sidecar", MERGE_TAGS) {
  const auto cell = [](int x, const std::string& label, const std::string& value) {
    return mag(use("a", x, 0) + "<< labels >>\nrlabel metal1 0 0 4 4 " + label + " X\n<< properties >>\nstring k " + value +
               "\n");
  };
  const auto m = merged(cell(0, "0", "one"), cell(10, "1", "two"), cell(20, "2", "three"));
  REQUIRE(m.resolution.choices().size() == 3);
  CHECK(resolved(m.resolution, {Take::mine, Take::mine, Take::mine}) == m.merge.text);
  CHECK(same_layout(resolved(m.resolution, {Take::theirs, Take::theirs, Take::theirs}), cell(20, "2", "three")));
  CHECK(same_layout(resolved(m.resolution, {Take::theirs, Take::mine, Take::theirs}), cell(20, "1", "three")));

  // Removed on one side, changed on the other.
  const auto gone = merged(cell(0, "0", "one"), mag(""), cell(20, "0", "one"));
  REQUIRE(gone.resolution.choices().size() == 1);
  CHECK(same_layout(resolved(gone.resolution, {Take::theirs}), mag(use("a", 20, 0))));
  const auto kept = merged(cell(0, "0", "one"), cell(20, "0", "one"), mag(""));
  REQUIRE(kept.resolution.choices().size() == 1);
  CHECK(same_layout(resolved(kept.resolution, {Take::theirs}), mag("")));
}

TEST_CASE("triangles in a conflict are swapped whole, or not at all", MERGE_TAGS) {
  const std::string base = mag("<< metal1 >>\nrect 0 0 10 10\n");
  const std::string tri = mag("<< metal1 >>\ntri 0 0 10 10 sw\n");
  const std::string erased = mag("");
  // Theirs is a triangle over the whole region.
  const auto whole = merged(base, erased, tri);
  REQUIRE(whole.resolution.choices().size() == 1);
  CHECK(same_layout(resolved(whole.resolution, {Take::theirs}), tri));
  // Ours is a triangle that reaches past what theirs changed.
  const auto partly = merged(base, tri, mag("<< metal1 >>\nrect 0 0 5 10\n"));
  REQUIRE(partly.resolution.choices().size() == 1);
  REQUIRE(partly.resolution.choices()[0].mine_only.has_value());
  const std::vector<Take> theirs = {Take::theirs};
  CHECK(partly.resolution.result(theirs).error().code == collab::codes::kMergeUnresolved);
  const std::vector<Take> mine = {Take::mine};
  CHECK(partly.resolution.result(mine).ok());
}

TEST_CASE("a whole-cell conflict takes theirs only from their file", MERGE_TAGS) {
  const std::string ours = mag("<< metal1 >>\nrect 0 0 1 1\n");
  const std::string theirs = mag("<< metal1 >>\nrect 0 0 2 2\n", "tech other\n");
  const auto m = collab::merge3(ours, ours, theirs, tiny(), options());
  REQUIRE(m.ok());
  const collab::Sidecar sidecar{"c", m.value().scale, m.value().conflicts};
  const std::vector<Take> take = {Take::theirs};
  const auto without = collab::resolve_sidecar(m.value().text, sidecar, std::nullopt, tiny(), options());
  REQUIRE(without.ok());
  CHECK(without.value().choices()[0].mine_only.has_value());
  CHECK_FALSE(without.value().result(take).ok());
  const auto with = collab::resolve_sidecar(m.value().text, sidecar, theirs, tiny(), options());
  REQUIRE(with.ok());
  CHECK(resolved(with.value(), take) == theirs);
}

TEST_CASE("a sidecar that does not describe its conflicts changes nothing", MERGE_TAGS) {
  const std::string file = mag("<< metal1 >>\nrect 0 0 10 10\n");
  const auto open = [&](const std::string& conflict) {
    const auto sidecar = collab::parse_sidecar(
        R"({"schema": 1, "cell": "c", "scale": [1, 1], "conflicts": [)" + conflict + "]}", collab::Limits{});
    REQUIRE(sidecar.ok());
    return collab::resolve_sidecar(file, sidecar.value(), std::nullopt, tiny(), options());
  };
  const auto elsewhere = open(R"({"kind": "paint", "plane": "metal1", "box": [0, 0, 5, 5],
                                  "ours": {}, "theirs": {"metal1": [[0, 0, 1, 1]]}, "base": {}})");
  REQUIRE(elsewhere.ok());
  CHECK(elsewhere.value().choices()[0].mine_only.has_value());
  for (const char* bad :
       {R"({"kind": "paint", "plane": "metal1", "box": [0, 0, 5, 5], "ours": {}, "theirs": {"metal1": [[5, 5, 1, 1]]}, "base": {}})",
        R"({"kind": "property", "key": "k", "ours": "string k a\nstring j b", "theirs": null, "base": null})",
        R"({"kind": "instance", "key": "a", "ours": "<< metal1 >>\nrect 0 0 1 1", "theirs": null, "base": null})",
        R"({"kind": "label", "key": "X", "ours": "<< end >>", "theirs": null, "base": null})"}) {
    INFO(bad);
    CHECK(open(bad).error().code == collab::codes::kMergeSidecar);
  }
}

TEST_CASE("areas DRC still has to check are no choice and are kept from both versions", SYNC_TAGS) {
  const std::string check = "<< checkpaint >>\nrect ";
  const auto only = versions(mag(check + "0 0 10 10\n"), mag(check + "20 0 30 10\n"));
  CHECK(only.choices().empty());
  const std::string mine = mag(check + "0 0 10 10\n<< metal1 >>\nrect 0 0 4 4\nrect 50 0 60 10\n");
  const std::string theirs = mag(check + "20 0 30 10\n<< metal1 >>\nrect 0 0 4 4\nrect 80 0 90 10\n");
  const auto r = versions(mine, theirs);
  REQUIRE(r.choices().size() == 2);
  CHECK(resolved(r, {Take::mine, Take::mine}) == mine);
  const std::string both = resolved(r, {Take::mine, Take::theirs});
  CHECK(both.find("<< checkpaint >>\nrect 0 0 10 10\nrect 20 0 30 10\n") != std::string::npos);
}

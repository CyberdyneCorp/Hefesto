// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The conflict sidecar (schema 1) and the merge helper's technology lookup
// (capability hefesto-collaboration-and-diff "Git-friendly workflow",
// "Diff and merge input limits"; Q-COLLAB-10, -14, -21, -27;
// openspec/changes/m10-diff-collab tasks 5.1, 5.5).

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "collab_fixture.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/merge/sidecar.hpp"
#include "hefesto/collab/merge/technology.hpp"

namespace collab = hefesto::collab;
namespace platform = hefesto::platform;
using collab::Box;

namespace {

collab::Sidecar sample() {
  collab::Sidecar s;
  s.cell = "top";
  s.scale = collab::Grid{1, 2};
  collab::Conflict paint{"paint", "active", Box{5, 0, 10, 10}, {}, {}, {}};
  paint.ours.paint["ndiffusion"] = {Box{5, 0, 10, 10}};
  paint.theirs.paint["pdiffusion"] = {Box{5, 0, 10, 10}};
  s.conflicts.push_back(paint);
  s.conflicts.push_back(collab::Conflict{"label", "A metal1 0 0 10 10", Box{0, 0, 10, 10}, {},
                                         collab::ConflictSide{"rlabel metal1 0 0 10 10 3 A", {}},
                                         collab::ConflictSide{"rlabel metal1 0 0 10 10 0 A", {}}});
  s.conflicts.push_back(collab::Conflict{"technology", "", std::nullopt, collab::ConflictSide{"drctest", {}},
                                         collab::ConflictSide{"scmos", {}}, collab::ConflictSide{"drctest", {}}});
  return s;
}

/// A file system whose PDK store finds technologies listed by name.
class FakeStore final : public platform::PdkStore {
 public:
  std::vector<platform::Path> roots() const override { return {}; }
  hefesto::diag::Outcome<platform::Path> find_technology(std::string_view name) override {
    if (name == "drctest") {
      return platform::Path{"/store/drctest.tech"};
    }
    return hefesto::diag::make("PLATFORM-PDK-001", "not found");
  }
};

}  // namespace

#define SIDECAR_TAGS "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow]"

TEST_CASE("the sidecar is schema 1 with keys in a fixed order", SIDECAR_TAGS) {
  const std::string text = collab::to_sidecar_json(sample());
  CHECK(text.starts_with("{\n  \"schema\": 1,\n  \"cell\": \"top\",\n  \"scale\": [\n    1,\n    2\n  ],\n"));
  CHECK(text.find("\"kind\": \"paint\",\n      \"plane\": \"active\",\n      \"box\": [") != std::string::npos);
  CHECK(text.find("\"ours\": null") != std::string::npos);
  CHECK(text.back() == '\n');
  CHECK(collab::sidecar_path("cells/top.mag") == "cells/top.mag.conflicts.json");
}

TEST_CASE("the sidecar reads back what was written", SIDECAR_TAGS) {
  const auto back = collab::parse_sidecar(collab::to_sidecar_json(sample()), collab::Limits{});
  REQUIRE(back.ok());
  CHECK(back.value() == sample());
}

TEST_CASE("a sidecar past its size limit is not read",
          "[cap:hefesto-collaboration-and-diff][req:Diff and merge input limits]") {
  CHECK(collab::Limits{}.sidecar_bytes == std::size_t{16} << 20U);
  collab::Limits limits;
  limits.sidecar_bytes = 16;
  const auto r = collab::parse_sidecar(collab::to_sidecar_json(sample()), limits);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == collab::codes::kLimitSidecar);
  CHECK(r.error().text.find("limit COLLAB-LIMIT-005, conflict sidecar read back, 16 bytes") != std::string::npos);
}

TEST_CASE("text that is not a schema-1 sidecar is refused", SIDECAR_TAGS) {
  const std::vector<std::string> inputs = {"", "[]", "{\"schema\":2}", "{\"schema\":1,\"cell\":\"a\",\"scale\":[1,1],\"conflicts\":{}}",
        "{\"schema\":1,\"cell\":\"a\",\"scale\":[0,1],\"conflicts\":[]}",
        "{\"schema\":1,\"cell\":\"a\",\"scale\":[1,1],\"conflicts\":[{\"kind\":\"x\"}]}",
        "{\"schema\":1,\"cell\":\"a\",\"scale\":[1,1],\"conflicts\":[{\"kind\":\"paint\",\"plane\":\"p\","
        "\"ours\":{\"m\":[[1,2,3]]},\"theirs\":{},\"base\":{}}]}",
        std::string(100, '[') + std::string(100, ']')};
  for (const std::string& bad : inputs) {
    INFO(bad);
    const auto r = collab::parse_sidecar(bad, collab::Limits{});
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == collab::codes::kMergeSidecar);
  }
}

TEST_CASE("the conflict line names the kind, key and box", SIDECAR_TAGS) {
  CHECK(collab::conflict_line("top.mag", sample().conflicts[0]) == "top.mag: conflict paint active at (5,0)-(10,10)");
  CHECK(collab::conflict_line("top.mag", sample().conflicts[2]) == "top.mag: conflict technology");
}

TEST_CASE("the merge technology: --tech, then the project, then the PDK store", SIDECAR_TAGS) {
  platform::MemoryFileSystem fs;
  FakeStore store;
  collab::TechnologyLookup lookup;
  lookup.start = "/repo/cells";
  lookup.tech_line = "drctest";
  lookup.store = &store;
  lookup.pinned = [](const hefesto::app::PdkPin& pin) -> hefesto::diag::Outcome<platform::Path> {
    return platform::Path{"/pdk/" + pin.variant + "@" + pin.version + ".tech"};
  };
  SECTION("the PDK store by the tech line") {
    const auto found = collab::find_merge_technology(fs, lookup);
    REQUIRE(found);
    CHECK(found->file == "/store/drctest.tech");
    CHECK(found->source == "PDK store");
  }
  SECTION("--tech overrides") {
    lookup.explicit_file = platform::Path{"/x/drctest.tech"};
    REQUIRE(collab::find_merge_technology(fs, lookup)->source == "--tech");
  }
  hefesto::app::ProjectFile project;
  project.pdk = hefesto::app::PdkPin{"drc", "drctest", std::string(40, 'a'), {}};
  SECTION("the nearest project up to the repository root") {
    REQUIRE(fs.create_directories("/repo/.git").ok());
    REQUIRE(hefesto::app::save_project(fs, "/repo", project).ok());
    const auto found = collab::find_merge_technology(fs, lookup);
    REQUIRE(found);
    CHECK(found->file == "/pdk/drctest@" + std::string(40, 'a') + ".tech");
    CHECK(found->source == "/repo/hefesto.project");
  }
  SECTION("a project above the repository root is not used") {
    REQUIRE(fs.create_directories("/repo/.git").ok());
    REQUIRE(hefesto::app::save_project(fs, "/", project).ok());
    CHECK(collab::find_merge_technology(fs, lookup)->source == "PDK store");
  }
  SECTION("a project pinning another PDK is not used (Q-COLLAB-27)") {
    project.pdk->variant = "sky130A";
    REQUIRE(hefesto::app::save_project(fs, "/repo", project).ok());
    CHECK(collab::find_merge_technology(fs, lookup)->source == "PDK store");
  }
  SECTION("nothing found") {
    lookup.tech_line = "scmos";
    CHECK_FALSE(collab::find_merge_technology(fs, lookup).has_value());
  }
}

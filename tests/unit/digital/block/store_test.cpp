// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The block store: indexing at project open, lazy loading through hook H1,
// shadowed cell files and isolated unreadable manifests
// (openspec/changes/m10-digital-flow tasks.md 3.3; Q-DIGITAL-12, -18; unit
// replay of DF-IMP-19).
//
// Owner: BLOCK (core workstream).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>

#include "block_fixture.hpp"
#include "hefesto/digital/block/store/store.hpp"

namespace digital = hefesto::digital;
namespace fs = std::filesystem;
using hefesto::digital::test::BlockSession;
using hefesto::digital::test::copy_tree;
using hefesto::digital::test::write_file;

#define DISCOVERY "[cap:digital-flow-block-import][req:Block discovery and loading]"
#define LIMITS "[cap:digital-flow-block-import][req:Block import input limits]"

namespace {

// A project with blocks spm and ctrl stored, opened in `s` (nothing loaded).
void stored_project(BlockSession& s) {
  BlockSession author;
  REQUIRE(author.import_final("spm_final").ok());
  REQUIRE(author.import_final("ctrl_final").ok());
  copy_tree(author.project / "blocks", s.project / "blocks");
}

bool read_any_of(const digital::BlockStore& store, std::string_view block) {
  const auto& read = store.files_read();
  return std::any_of(read.begin(), read.end(), [&](const fs::path& p) {
    return p.generic_string().find("/blocks/" + std::string{block} + "/") != std::string::npos;
  });
}

constexpr std::string_view kTopUsingSpm =
    "magic\ntech sky130A\ntimestamp 1\nuse spm u_spm\ntransform 1 0 0 0 1 0\nbox 0 0 10000 8000\n<< end >>\n";

}  // namespace

TEST_CASE("Block loaded on first use", DISCOVERY) {
  BlockSession s;
  stored_project(s);
  write_file(s.project / "top.mag", kTopUsingSpm);
  REQUIRE(digital::open_project_blocks(s.editor(), s.project).empty());
  CHECK(s.store().names() == std::vector<std::string>{"ctrl", "spm"});  // both manifests indexed
  CHECK(s.store().files_read().empty());                               // no view read at open
  s.editor().search_paths.path = {s.project.string()};
  REQUIRE(s.editor().windows.open_frame(nullptr).ok());
  REQUIRE(s.session.run("load top").ok());
  s.editor().box = hefesto::db::Rect{0, 0, 100, 100};
  REQUIRE(s.session.run("expand").ok());
  CHECK(s.store().find("spm")->loaded);
  CHECK(read_any_of(s.store(), "spm"));
  CHECK_FALSE(s.store().find("ctrl")->loaded);
  CHECK_FALSE(read_any_of(s.store(), "ctrl"));  // no view file of ctrl is read
  CHECK(s.editor().cells.find("spm")->flags().available);
}

TEST_CASE("Cell file shadowed by a block", DISCOVERY) {
  BlockSession s;
  stored_project(s);
  write_file(s.project / "spm.mag", "magic\ntech sky130A\ntimestamp 1\n<< end >>\n");
  REQUIRE(digital::open_project_blocks(s.editor(), s.project).empty());
  s.editor().search_paths.path = {s.project.string()};
  const auto result = s.session.run("load spm");
  REQUIRE(result.ok());
  const auto shadow = std::find_if(result.diagnostics.begin(), result.diagnostics.end(),
                                   [](const auto& d) { return d.code == "DIGITAL-BLOCK-012"; });
  REQUIRE(shadow != result.diagnostics.end());
  CHECK(shadow->text.find("spm.mag") != std::string::npos);
  CHECK(shadow->text.find("blocks/spm/block.json") != std::string::npos);
  CHECK(s.editor().cells.find("spm")->properties().find("HEFESTO_BLOCK") != nullptr);  // the block is used
}

// Regression (golden DF-IMP-19): a spm.mag in the project folder was only
// noticed when the project folder was on the cell search path; the scenario
// names "a file spm.mag in the project folder".
TEST_CASE("Cell file shadowed by a block when the project folder is not on the search path", DISCOVERY) {
  BlockSession s;
  stored_project(s);
  write_file(s.project / "spm.mag", "magic\ntech sky130A\ntimestamp 1\n<< end >>\n");
  REQUIRE(digital::open_project_blocks(s.editor(), s.project).empty());
  s.editor().search_paths.path = {s.scratch.dir.string()};
  const auto result = s.session.run("load spm");
  REQUIRE(result.ok());
  const auto shadow = std::find_if(result.diagnostics.begin(), result.diagnostics.end(),
                                   [](const auto& d) { return d.code == "DIGITAL-BLOCK-012"; });
  REQUIRE(shadow != result.diagnostics.end());
  CHECK(shadow->text.find("spm.mag") != std::string::npos);
}

TEST_CASE("an unreadable manifest leaves only that block unavailable (DF-IMP-19)", DISCOVERY) {
  BlockSession s;
  stored_project(s);
  write_file(s.project / "blocks" / "ctrl" / "block.json", "{ not json");
  const auto problems = digital::open_project_blocks(s.editor(), s.project);
  REQUIRE(problems.size() == 1);
  CHECK(problems.front().code == "DIGITAL-BLOCK-002");
  CHECK(problems.front().text.find("ctrl") != std::string::npos);
  REQUIRE(s.store().find("ctrl") != nullptr);
  CHECK_FALSE(s.store().find("ctrl")->manifest.has_value());
  CHECK(s.store().load(s.editor(), "spm").ok());  // the rest of the project opens
  auto ctrl = s.store().load(s.editor(), "ctrl");
  REQUIRE_FALSE(ctrl.ok());
  CHECK(ctrl.error().code == "DIGITAL-BLOCK-002");
}

TEST_CASE("Oversized manifest", LIMITS) {
  BlockSession s;
  stored_project(s);
  write_file(s.project / "blocks" / "spm" / "block.json", std::string(2 * digital::kMiB, ' '));
  const auto problems = digital::open_project_blocks(s.editor(), s.project);
  REQUIRE(problems.size() == 1);
  CHECK(problems.front().code == "DIGITAL-BLOCK-018");
  CHECK(problems.front().text.find("1 MiB") != std::string::npos);
  CHECK(s.store().find("ctrl")->manifest.has_value());
}

TEST_CASE("a manifest path escaping the folder makes the block unavailable at open", DISCOVERY) {
  BlockSession s;
  stored_project(s);
  const fs::path manifest = s.project / "blocks" / "spm" / "block.json";
  std::string text = hefesto::digital::test::read_file(manifest);
  text.replace(text.find("lef/spm.lef"), 11, "../../etc/passwd");
  write_file(manifest, text);
  const auto problems = digital::open_project_blocks(s.editor(), s.project);
  REQUIRE(problems.size() == 1);
  CHECK(problems.front().code == "DIGITAL-BLOCK-003");
  CHECK(problems.front().text.find("../../etc/passwd") != std::string::npos);
  CHECK(s.store().files_read().empty());
}

TEST_CASE("temporary and undo folders are not indexed", DISCOVERY) {
  BlockSession s;
  stored_project(s);
  copy_tree(s.project / "blocks" / "spm", s.project / "blocks" / ".spm.tmp");
  REQUIRE(digital::open_project_blocks(s.editor(), s.project).empty());
  CHECK(s.store().names() == std::vector<std::string>{"ctrl", "spm"});
}

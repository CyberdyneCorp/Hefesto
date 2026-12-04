// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook H4 (openspec/changes/m10-digital-flow design D3; Q-DIGITAL-5): the
// `gds write` pre-write validator list. A refusing validator stops the write
// before any file is opened; the digital validator refuses while an
// abstract-only block is in the written hierarchy and lets a full block
// through; with no validator the write is unchanged.
//
// Owner: IMPORT (core workstream).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>

#include "block/block_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/digital/block/import/import.hpp"
#include "hefesto/gds/write/validators.hpp"

namespace db = hefesto::db;
namespace digital = hefesto::digital;
namespace fs = std::filesystem;
using hefesto::digital::test::BlockSession;

#define SOURCES "[cap:digital-flow-block-import][req:Import sources]"

namespace {

// A cell `top` holding one use of `block`, loaded as the edit cell.
void place_in_top(BlockSession& s, const std::string& block) {
  db::CellDef* child = s.editor().cells.find(block);
  REQUIRE(child != nullptr);
  auto top = s.editor().cells.create("top", s.editor().technology->plane_count());
  REQUIRE(top.ok());
  top.value()->flags().available = true;
  db::PlaceOptions options;
  options.id = "u_" + block;
  REQUIRE(db::place(*top.value(), *child, options).ok());
  REQUIRE(s.editor().windows.open_frame(nullptr).ok());
  REQUIRE(s.session.run("load top").ok());
}

}  // namespace

TEST_CASE("a registered pre-write validator refuses gds write before any file opens", SOURCES) {
  BlockSession s;
  auto top = s.editor().cells.create("plain", s.editor().technology->plane_count());
  REQUIRE(top.ok());
  top.value()->flags().available = true;
  REQUIRE(s.editor().windows.open_frame(nullptr).ok());
  REQUIRE(s.session.run("load plain").ok());
  const fs::path out = s.scratch.dir / "plain.gds";
  int calls = 0;
  hefesto::gds::register_pre_write_validator("test.refuse", [&](auto&, const db::CellDef& root) {
    ++calls;
    return root.name() == "plain" ? hefesto::diag::Status{hefesto::diag::make("CMD-USAGE-001", "refused by test")}
                                  : hefesto::diag::Status{hefesto::diag::Done{}};
  });
  const auto refused = s.session.run("gds write " + out.string());
  hefesto::gds::unregister_pre_write_validator("test.refuse");
  CHECK_FALSE(refused.ok());
  CHECK(calls == 1);
  CHECK_FALSE(fs::exists(out));
  const auto written = s.session.run("gds write " + out.string());
  for (const auto& d : written.diagnostics) {
    UNSCOPED_INFO(d.code << ": " << d.text);
  }
  CHECK(written.ok());  // unchanged without the validator
  CHECK(fs::exists(out));
}

TEST_CASE("GDS output is refused while an abstract-only block is in the hierarchy (Q-DIGITAL-5)", SOURCES) {
  BlockSession s;
  digital::ImportSource source;
  source.kind = digital::ImportKind::files;
  source.files = {s.fixture("spm_final") / "lef" / "spm.lef"};
  auto plan = digital::plan_import(source, s.view(), s.store().limits());
  REQUIRE(plan.ok());
  REQUIRE(digital::commit_import(s.editor(), plan.value()).ok());
  place_in_top(s, "spm");
  const fs::path out = s.scratch.dir / "top.gds";
  const auto result = s.session.run("gds write " + out.string());
  REQUIRE_FALSE(result.ok());
  const auto refusal = std::find_if(result.diagnostics.begin(), result.diagnostics.end(),
                                    [](const auto& d) { return d.code == "DIGITAL-BLOCK-004"; });
  REQUIRE(refusal != result.diagnostics.end());
  CHECK(refusal->severity == hefesto::diag::Severity::error);
  CHECK(refusal->text.find("block spm") != std::string::npos);
  CHECK_FALSE(fs::exists(out));
}

TEST_CASE("GDS output with a full block is written", SOURCES) {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  place_in_top(s, "spm");
  const fs::path out = s.scratch.dir / "top.gds";
  CHECK(s.session.run("gds write " + out.string()).ok());
  CHECK(fs::exists(out));
}

// Regression (Q-DIGITAL-45): a block with a GDS view switched to the abstract
// representation holds only LEF geometry; writing it would put the abstract
// into the GDS, so the write is refused until it is full again.
TEST_CASE("GDS output of a block shown abstract",
          "[cap:digital-flow-block-import][req:Abstract and full representations]") {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  REQUIRE(s.session.run("block representation spm abstract").ok());
  place_in_top(s, "spm");
  const fs::path out = s.scratch.dir / "top.gds";
  const auto result = s.session.run("gds write " + out.string());
  REQUIRE_FALSE(result.ok());
  const auto refusal = std::find_if(result.diagnostics.begin(), result.diagnostics.end(),
                                    [](const auto& d) { return d.code == "DIGITAL-BLOCK-004"; });
  REQUIRE(refusal != result.diagnostics.end());
  CHECK(refusal->text.find("block representation spm full") != std::string::npos);
  CHECK_FALSE(fs::exists(out));
  REQUIRE(s.session.run("block representation spm full").ok());
  CHECK(s.session.run("gds write " + out.string()).ok());
}

// Regression: the DEF inspection cell <block>__def is never used for GDS
// output ("DEF view inspection").
TEST_CASE("GDS output of a DEF inspection cell is refused",
          "[cap:digital-flow-block-import][req:DEF view inspection]") {
  BlockSession s;
  REQUIRE(s.import_final("spm_final").ok());
  auto def_cell = s.editor().cells.create("spm__def", s.editor().technology->plane_count());
  REQUIRE(def_cell.ok());
  def_cell.value()->flags().available = true;
  db::set_property(*def_cell.value(), "HEFESTO_BLOCK_DEF", db::PropertyValue{std::string{"spm"}});
  REQUIRE(s.editor().windows.open_frame(nullptr).ok());
  REQUIRE(s.session.run("load spm__def").ok());
  const fs::path out = s.scratch.dir / "spm__def.gds";
  const auto result = s.session.run("gds write " + out.string());
  REQUIRE_FALSE(result.ok());
  const auto refusal = std::find_if(result.diagnostics.begin(), result.diagnostics.end(),
                                    [](const auto& d) { return d.code == "DIGITAL-BLOCK-008"; });
  REQUIRE(refusal != result.diagnostics.end());
  CHECK(refusal->text.find("DEF inspection cell of block spm") != std::string::npos);
  CHECK_FALSE(fs::exists(out));
}

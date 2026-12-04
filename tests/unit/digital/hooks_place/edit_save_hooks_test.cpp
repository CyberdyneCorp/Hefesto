// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The hooks H2 (`.mag` save skips block cells) and H3 (read-only refusal
// explainers) of openspec/changes/m10-digital-flow design D3, exercised
// through the CELL and MODEL commands: with no block and no explainer
// every result is unchanged; with them, the block is never written and the
// refusal comes from the explainer.
// Owner: PLACE (m10-digital-flow round 1, hooks H2 and H3).

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>

#include "../../cell/hier_session.hpp"
#include "hefesto/cell/diag_codes.hpp"
#include "hefesto/cell/mag_io.hpp"
#include "hefesto/db/diag_codes.hpp"
#include "hefesto/db/read_only_hook.hpp"
#include "hefesto/digital/place/place.hpp"

namespace cell = hefesto::cell;
namespace db = hefesto::db;
namespace diag = hefesto::diag;
using cell::test::HierSession;
using cell::test::last_message;

namespace {

constexpr std::string_view kTestKey = "zz-test";
/// The marker the test explainer answers for (the digital explainer, also
/// registered in this executable, answers for HEFESTO_BLOCK cells).
constexpr std::string_view kTestMarker = "TEST_READ_ONLY";

/// Removes the test explainer when the test ends, however it ends.
struct ExplainerGuard {
  ExplainerGuard() {
    db::set_read_only_explainer(std::string{kTestKey}, [](const db::CellDef& def) -> std::optional<diag::Diagnostic> {
      if (def.properties().find(kTestMarker) == nullptr) {
        return std::nullopt;
      }
      return diag::make(db::codes::kNoEditCell, def.name() + " is a read-only test cell");
    });
  }
  ~ExplainerGuard() { db::clear_read_only_explainer(kTestKey); }
  ExplainerGuard(const ExplainerGuard&) = delete;
  ExplainerGuard& operator=(const ExplainerGuard&) = delete;
};

/// `top` holding instance `x1` of `spm`; `spm` read-only, a block when `block`.
struct BlockFixture {
  HierSession s;
  db::CellDef* spm = nullptr;
  db::CellUse* x1 = nullptr;

  explicit BlockFixture(bool block) {
    spm = s.cell("spm");
    s.paint(*spm, "metal1", db::Rect{0, 0, 10, 10});
    spm->set_file_path("/work/spm");
    if (block) {
      spm->properties().put(std::string{cell::kBlockCellProperty}, std::string{"spm"});
    }
    spm->flags().no_edit = true;
    x1 = s.place(*s.top, *spm, db::kIdentity, "x1");
  }
};

}  // namespace

TEST_CASE("H2: save refuses a block cell and writes no file",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  BlockFixture f{true};
  f.s.ok("load spm");
  db::mark_modified(*f.spm);  // even a modified block is not written
  const auto r = f.s.run("save");
  REQUIRE_FALSE(r.ok());
  CHECK(r.diagnostics.back().code == cell::codes::kWriteRefused);
  CHECK(last_message(r).find("spm is an imported block") != std::string::npos);
  CHECK_FALSE(f.s.services.files().exists("/work/spm.mag"));
}

TEST_CASE("H2: save as a new name keeps a block cell read-only and writes nothing",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  BlockFixture f{true};
  f.s.ok("load spm");
  const auto r = f.s.run("save spm_copy");
  REQUIRE_FALSE(r.ok());
  CHECK(f.spm->flags().no_edit);
  CHECK(f.spm->name() == "spm");
  CHECK_FALSE(f.s.services.files().exists("/work/spm_copy.mag"));
}

TEST_CASE("H2: writeall skips a block cell and still writes the others",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  BlockFixture f{true};
  db::mark_modified(*f.spm);
  db::mark_modified(*f.s.top);
  f.s.top->set_file_path("/work/top");
  const auto r = f.s.run("writeall force");
  REQUIRE(r.ok());
  CHECK(f.s.services.files().exists("/work/top.mag"));
  CHECK_FALSE(f.s.services.files().exists("/work/spm.mag"));
  for (const auto& d : r.diagnostics) {
    CHECK(d.text.find("'spm'") == std::string::npos);  // not even the "not writeable" note
  }
}

TEST_CASE("H2: a read-only cell without the block property is handled as before",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  BlockFixture f{false};
  db::mark_modified(*f.spm);
  const auto r = f.s.run("writeall force");
  REQUIRE(r.ok());
  bool noted = false;
  for (const auto& d : r.diagnostics) {
    noted = noted || d.text == "Cell 'spm' is not writeable;  modified cell not written.";
  }
  CHECK(noted);
}

TEST_CASE("H3: edit of a read-only cell names it through the explainer",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  const ExplainerGuard guard;
  BlockFixture f{false};
  f.spm->properties().put(std::string{kTestMarker}, std::string{"1"});
  f.s.select_use(*f.x1);
  const auto r = f.s.run("edit");
  REQUIRE_FALSE(r.ok());
  CHECK(last_message(r) == "spm is a read-only test cell");
  CHECK(f.s.editor.edit_cell == f.s.top);
}

TEST_CASE("H3: without an answer the edit refusal keeps Magic's text",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  const ExplainerGuard guard;
  BlockFixture f{false};  // the explainer answers only for marked cells
  f.s.select_use(*f.x1);
  const auto r = f.s.run("edit");
  REQUIRE_FALSE(r.ok());
  CHECK(last_message(r) == "File /work/spm is not writeable.  Edit not set.");
}

TEST_CASE("H3: paint into a read-only edit cell is refused with the explainer's text",
          "[cap:digital-flow-block-import][req:Read-only block cells]") {
  const ExplainerGuard guard;
  BlockFixture f{false};
  f.spm->properties().put(std::string{kTestMarker}, std::string{"1"});
  f.s.editor.edit_cell = f.spm;
  f.s.editor.edit_root = f.spm;
  f.s.box(0, 0, 4, 4);
  f.s.editor.box_root = f.spm;
  const auto r = f.s.run("paint metal1");
  REQUIRE_FALSE(r.ok());
  CHECK(last_message(r) == "spm is a read-only test cell");
  CHECK(f.spm->bbox() == db::Rect{0, 0, 10, 10});
}

TEST_CASE("H3: the digital explainer names the block on edit (DIGITAL-BLOCK-008)",
          "[cap:digital-flow-block-import][req:Read-only block cells][golden:DF-IMP-09]") {
  hefesto::digital::install_place_hooks();
  BlockFixture f{true};
  f.s.select_use(*f.x1);
  const auto r = f.s.run("edit");
  REQUIRE_FALSE(r.ok());
  CHECK(r.diagnostics.back().code == "DIGITAL-BLOCK-008");
  CHECK(last_message(r).starts_with("spm is a read-only imported block (block spm)"));
  CHECK(f.s.editor.edit_cell == f.s.top);
}

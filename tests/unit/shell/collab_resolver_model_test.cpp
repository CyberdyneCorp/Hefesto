// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The conflict resolver and the change-on-disk prompt as view models
// (capability hefesto-collaboration-and-diff "Document sync" and
// "Git-friendly workflow"; openspec/changes/m10-diff-collab tasks 8.4, 11.6,
// 11.7; board CollabConflicts.dc.html).

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

#include "collab_fixture.hpp"
#include "fake_versions.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/collab/merge/sidecar.hpp"
#include "hefesto/collab/snapshot/cell_text.hpp"
#include "hefesto/shell/collab_resolver_model.hpp"

namespace collab = hefesto::collab;
namespace codes = hefesto::collab::codes;
namespace shell = hefesto::shell;
using collab::Take;
using collab::test::FakeVersions;
using collab::test::mag;
using collab::test::Session;

#define SYNC_TAGS "[cap:hefesto-collaboration-and-diff][req:Document sync]"
#define GIT_TAGS "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow]"

namespace {

struct Desk : Session {
  FakeVersions* versions = nullptr;
  Desk() {
    editor.cell_session.host = hefesto::cell::make_memory_file_host(files(), "/w");
    auto service = std::make_unique<FakeVersions>(files());
    versions = service.get();
    editor.cell_session.disk.service = std::move(service);
  }
  void open(const std::string& text) {
    write("/w/inv.mag", text);
    REQUIRE(run("load /w/inv").ok());
  }
  void paint(const std::string& box) {
    REQUIRE(run("box " + box).ok());
    REQUIRE(run("paint metal1").ok());
  }
  std::string disk() { return files().read("/w/inv.mag").value(); }
  std::string cell() { return collab::write_cell_text(editor, *editor.cells.find("inv")); }
  bool modified() { return editor.cells.find("inv")->flags().modified; }

  /// Merges into /w/inv.mag as the merge driver does, and loads the result.
  void merge(const std::string& base, const std::string& ours, const std::string& theirs) {
    collab::MergeOptions options;
    options.cell = "inv";
    const auto m = collab::merge3(base, ours, theirs, editor.technology.get(), options);
    REQUIRE(m.ok());
    REQUIRE_FALSE(m.value().conflicts.empty());
    write("/w/inv.mag.conflicts.json", collab::to_sidecar_json({"inv", m.value().scale, m.value().conflicts}));
    open(m.value().text);
  }
};

bool same_layout(const std::string& a, const std::string& b) {
  return !collab::test::diff_texts(a, b).has_layout_differences();
}

shell::ConflictResolverModel opened(hefesto::diag::Outcome<shell::ConflictResolverModel> model) {
  if (!model.ok()) {
    FAIL(model.error().text);
  }
  return std::move(model).value();
}

const std::string kBase = mag("<< properties >>\nstring k one\n");
const std::string kOurs = mag("<< ndiffusion >>\nrect 0 0 10 10\n<< properties >>\nstring k two\n");
const std::string kTheirs = mag("<< polysilicon >>\nrect 5 0 15 10\n<< properties >>\nstring k three\n");

}  // namespace

TEST_CASE("resolving every merge conflict saves the cell and removes the sidecar", GIT_TAGS) {
  Desk d;
  d.merge(kBase, kOurs, kTheirs);
  CHECK(shell::ConflictResolverModel::pending_conflicts(d.editor, d.files(), "inv") == 2U);
  auto m = opened(shell::ConflictResolverModel::open_merge(d.editor, d.files(), "inv"));
  CHECK(m.title() == "Resolve merge conflicts in inv");
  auto rows = m.rows();
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].kind == "paint");
  CHECK(rows[0].where == "active");
  CHECK(rows[0].box == "(5,0)–(10,10)");
  CHECK(rows[1].kind == "property");
  CHECK(rows[1].box == "—");
  CHECK(m.save_tooltip() == "Resolve every conflict first (2 left)");

  // Save does nothing while a conflict is open.
  const std::string before = d.disk();
  m.choose(0, Take::theirs);
  CHECK(m.progress() == "1 of 2 resolved");
  CHECK_FALSE(m.can_save());
  CHECK(m.save(*d.dispatcher).error().code == codes::kMergeUnresolved);
  CHECK(d.disk() == before);
  CHECK(d.files().exists("/w/inv.mag.conflicts.json"));

  m.choose(1, Take::mine);
  CHECK(m.can_save());
  CHECK(m.save_tooltip().empty());
  const auto saved = m.save(*d.dispatcher);
  if (!saved.ok()) {
    FAIL(saved.error().text);
  }
  CHECK(saved.value() == "Saved inv; /w/inv.mag.conflicts.json removed. Run git add /w/inv.mag");
  const std::string expected =
      mag("<< ndiffusion >>\nrect 0 0 5 10\n<< polysilicon >>\nrect 5 0 15 10\n<< properties >>\nstring k two\n");
  CHECK(same_layout(d.disk(), expected));
  CHECK(same_layout(d.cell(), expected));  // the open cell too
  CHECK_FALSE(d.modified());
  CHECK_FALSE(d.files().exists("/w/inv.mag.conflicts.json"));
  CHECK_FALSE(shell::ConflictResolverModel::pending_conflicts(d.editor, d.files(), "inv"));
}

TEST_CASE("edits made before the resolver opens are kept", GIT_TAGS) {
  Desk d;
  d.merge(kBase, kOurs, kTheirs);
  d.paint("50 0 60 10");
  auto m = opened(shell::ConflictResolverModel::open_merge(d.editor, d.files(), "inv"));
  m.choose(0, Take::theirs);
  m.choose(1, Take::theirs);
  REQUIRE(m.save(*d.dispatcher).ok());
  CHECK(d.disk().find("<< metal1 >>\nrect 50 0 60 10\n") != std::string::npos);
}

TEST_CASE("the resolver writes nothing over what changed since it opened", GIT_TAGS) {
  Desk d;
  d.merge(kBase, kOurs, kTheirs);
  const auto ready = [&] {
    auto m = opened(shell::ConflictResolverModel::open_merge(d.editor, d.files(), "inv"));
    m.choose(0, Take::theirs);
    m.choose(1, Take::theirs);
    return m;
  };
  const std::string sidecar = d.files().read("/w/inv.mag.conflicts.json").value();
  SECTION("the cell") {
    auto m = ready();
    d.paint("50 0 60 10");
    CHECK(m.save(*d.dispatcher).error().code == codes::kMergeUnresolved);
    CHECK(d.modified());
  }
  SECTION("the sidecar") {
    auto m = ready();
    d.write("/w/inv.mag.conflicts.json", sidecar + "\n");
    CHECK(m.save(*d.dispatcher).error().code == codes::kMergeSidecar);
  }
  SECTION("the file") {
    auto m = ready();
    d.write("/w/inv.mag", kTheirs);
    CHECK(m.save(*d.dispatcher).error().code == codes::kSyncChanged);
    CHECK(d.disk() == kTheirs);
  }
  CHECK(d.files().exists("/w/inv.mag.conflicts.json"));
}

TEST_CASE("a sidecar that cannot be read opens nothing", GIT_TAGS) {
  Desk d;
  d.open(kOurs);
  CHECK(shell::ConflictResolverModel::open_merge(d.editor, d.files(), "inv").error().code == codes::kMergeSidecar);
  d.write("/w/inv.mag.conflicts.json", "{}");
  CHECK(shell::ConflictResolverModel::open_merge(d.editor, d.files(), "inv").error().code == codes::kMergeSidecar);
  CHECK_FALSE(shell::ConflictResolverModel::pending_conflicts(d.editor, d.files(), "inv"));
  d.write("/w/inv.mag.conflicts.json", std::string((std::size_t{16} << 20U) + 1, ' '));
  CHECK(shell::ConflictResolverModel::open_merge(d.editor, d.files(), "inv").error().code == codes::kLimitSidecar);
}

TEST_CASE("Conflict on sync", SYNC_TAGS) {
  Desk d;
  d.open(mag("<< metal1 >>\nrect 0 0 10 10\nrect 0 50 10 60\n"));
  d.write("/versions/7", mag("<< metal1 >>\nrect 0 0 10 10\nrect 40 50 50 60\n"));
  d.versions->conflicts = {{"7", "iPad", 0, "/versions/7"}};
  // Both versions are presented, and nothing is merged by itself.
  auto m = opened(shell::ConflictResolverModel::open_sync(d.editor, d.files(), "inv", d.versions->conflicts.front()));
  CHECK(m.title() == "Resolve sync conflict in inv");
  CHECK(m.mine_name() == "this device");
  CHECK(m.theirs_name() == "iPad");
  const auto rows = m.rows();
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].kind == "region 1");
  CHECK(rows[0].changes == "metal1 only in mine");
  CHECK(rows[1].kind == "region 2");
  CHECK_FALSE(m.can_save());
  m.choose(0, Take::mine);
  m.choose(1, Take::theirs);
  CHECK(d.versions->resolved.empty());
  REQUIRE(m.save(*d.dispatcher).ok());
  CHECK(d.versions->resolved == std::vector<std::string>{"7"});
  CHECK(same_layout(d.disk(), mag("<< metal1 >>\nrect 0 0 10 10\nrect 0 50 10 60\nrect 40 50 50 60\n")));
  CHECK(d.run("save").ok());  // the session knows the file it wrote

  CHECK(shell::ConflictResolverModel::open_sync(d.editor, d.files(), "inv", {"8", "", 0, "/versions/8"}).error().code ==
        codes::kSyncConflictUnreadable);
}

TEST_CASE("a cell changed on disk asks when the window gains focus", SYNC_TAGS) {
  Desk d;
  const std::string other = mag("<< metal1 >>\nrect 0 0 5 5\n");
  d.open(mag("<< metal1 >>\nrect 0 0 10 10\n"));
  shell::DiskChangeModel m(d.editor);
  m.on_focus();
  CHECK_FALSE(m.prompt());
  d.paint("50 0 60 10");
  d.write("/w/inv.mag", other);
  m.on_focus();
  m.on_focus();  // asked once
  const auto p = m.prompt();
  REQUIRE(p);
  CHECK(p->title == "inv changed on disk");
  CHECK(p->unsaved);
  CHECK(p->reload_accessibility == "Reload inv from disk, discarding unsaved changes");
  CHECK(p->keep_accessibility == "Keep my version of inv");

  SECTION("Reload") {
    REQUIRE(m.reload(*d.dispatcher).ok());
    CHECK(same_layout(d.cell(), other));
    CHECK_FALSE(d.modified());
  }
  SECTION("Keep mine") {
    const std::string mine = d.cell();
    REQUIRE(m.keep_mine(*d.dispatcher).ok());
    CHECK(d.disk() == other);  // nothing is written until the next save
    m.on_focus();
    CHECK_FALSE(m.prompt());
    REQUIRE(d.run("save").ok());
    CHECK(same_layout(d.disk(), mine));
  }
  SECTION("Compare") {
    const auto r = m.compare(*d.dispatcher);
    REQUIRE(r.ok());
    CHECK_FALSE(Session::texts(r, codes::kDiffReport).empty());
    CHECK(d.disk() == other);
    CHECK(d.modified());
    CHECK(m.prompt());  // still to be answered
    return;
  }
  CHECK_FALSE(m.prompt());
}

TEST_CASE("a refused save asks, and Keep mine then saves", SYNC_TAGS) {
  Desk d;
  d.open(mag("<< metal1 >>\nrect 0 0 10 10\n"));
  d.paint("50 0 60 10");
  shell::DiskChangeModel m(d.editor);
  m.on_save_result("inv", hefesto::cmd::CommandResult::success());
  CHECK_FALSE(m.prompt());
  const std::string other = mag("<< metal1 >>\nrect 0 0 5 5\n");
  d.write("/w/inv.mag", other);
  m.on_save_result("inv", d.run("save"));
  const auto p = m.prompt();
  REQUIRE(p);
  CHECK(p->on_save);
  CHECK(p->title == "inv changed on disk, not saved");
  CHECK(p->keep_accessibility == "Keep my version of inv and save it");
  CHECK(d.disk() == other);
  REQUIRE(m.keep_mine(*d.dispatcher).ok());
  CHECK(d.disk().find("<< metal1 >>\nrect 0 0 10 10\nrect 50 0 60 10\n") != std::string::npos);
  CHECK_FALSE(d.modified());
  CHECK_FALSE(d.files().exists("inv.mag"));  // its own file, not one in the working folder
  CHECK_FALSE(m.prompt());
}

TEST_CASE("several changed cells are asked about one after the other", SYNC_TAGS) {
  Desk d;
  d.write("/w/b.mag", mag(""));
  REQUIRE(d.run("load /w/b").ok());
  d.open(mag(""));
  shell::DiskChangeModel m(d.editor);
  for (const char* f : {"/w/inv.mag", "/w/b.mag"}) {
    d.write(f, mag("<< metal1 >>\nrect 0 0 5 5\n"));
  }
  m.on_focus();
  REQUIRE(m.prompt());
  CHECK(m.prompt()->cell == "b");
  CHECK_FALSE(m.prompt()->unsaved);
  CHECK(m.prompt()->reload_accessibility == "Reload b from disk");
  REQUIRE(m.reload(*d.dispatcher).ok());
  REQUIRE(m.prompt());
  CHECK(m.prompt()->cell == "inv");
}

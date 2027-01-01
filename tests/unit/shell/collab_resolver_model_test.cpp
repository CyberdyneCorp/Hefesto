// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The conflict resolver and the change-on-disk prompt as view models
// (capability hefesto-collaboration-and-diff "Document sync" and
// "Git-friendly workflow"; openspec/changes/m10-diff-collab tasks 8.4, 11.6,
// 11.7; board CollabConflicts.dc.html).

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "collab_fixture.hpp"
#include "fake_versions.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/collab/merge/sidecar.hpp"
#include "hefesto/collab/snapshot/cell_text.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/drc/engine/marking.hpp"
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

constexpr const char* kKept = "/state/replaced-files";

struct Desk : Session {
  FakeVersions* versions = nullptr;
  Desk() {
    editor.cell_session.host = hefesto::cell::make_memory_file_host(files(), "/w");
    auto service = std::make_unique<FakeVersions>(files());
    versions = service.get();
    editor.cell_session.disk.service = std::move(service);
    editor.cell_session.replaced_directory = kKept;
  }
  /// The copies of replaced files, oldest name first.
  std::vector<std::string> kept() {
    std::vector<std::string> out;
    if (const auto folders = files().list(kKept); folders.ok()) {
      for (const auto& folder : folders.value()) {
        out.push_back((folder / "inv.mag.replaced").generic_string());
      }
    }
    return out;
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
  REQUIRE(d.kept().size() == 1);
  CHECK(saved.value() == "Saved inv; /w/inv.mag.conflicts.json removed. The file it replaced is kept as " +
                             d.kept().front() + ". Run git add /w/inv.mag");
  CHECK(d.files().read(d.kept().front()).value() == before);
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
  shell::DiskChangeModel m(d.editor, d.files());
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
    const auto r = m.keep_mine(*d.dispatcher);
    REQUIRE(r.ok());
    CHECK(Session::texts(r, codes::kSyncKept).size() == 1);
    CHECK(d.disk() == other);  // nothing is written until the next save
    REQUIRE(d.kept().size() == 1);  // but that save will replace it, so the copy is made now
    CHECK(d.files().read(d.kept().front()).value() == other);
    m.on_focus();
    CHECK_FALSE(m.prompt());
    REQUIRE(d.run("save").ok());
    CHECK(same_layout(d.disk(), mine));
    CHECK(d.kept().size() == 1);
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
  shell::DiskChangeModel m(d.editor, d.files());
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
  REQUIRE(d.kept().size() == 1);
  CHECK(d.files().read(d.kept().front()).value() == other);
}

TEST_CASE("Keep mine keeps every version it replaces", SYNC_TAGS) {
  Desk d;
  d.open(mag("<< metal1 >>\nrect 0 0 10 10\n"));
  shell::DiskChangeModel m(d.editor, d.files());
  std::set<std::string> others;
  for (int i = 1; i <= 3; ++i) {
    d.paint("50 0 60 " + std::to_string(10 * i));
    others.insert(mag("<< metal1 >>\nrect 0 0 5 " + std::to_string(i) + "\n"));
    d.write("/w/inv.mag", mag("<< metal1 >>\nrect 0 0 5 " + std::to_string(i) + "\n"));
    m.on_save_result("inv", d.run("save"));
    const auto r = m.keep_mine(*d.dispatcher);
    REQUIRE(r.ok());
    REQUIRE(Session::texts(r, codes::kSyncKept).size() == 1);
  }
  std::set<std::string> kept;
  for (const std::string& path : d.kept()) {
    kept.insert(d.files().read(path).value());
  }
  CHECK(kept == others);
  // A plain save makes no copy.
  d.paint("80 0 90 10");
  REQUIRE(d.run("save").ok());
  CHECK(d.kept().size() == 3);
}

TEST_CASE("a file that cannot be backed up is not replaced", SYNC_TAGS) {
  Desk d;
  // No home directory, so no folder to keep it in.
  d.editor.cell_session.replaced_directory.clear();
  d.editor.path_variables.variable = [](std::string_view) { return std::nullopt; };
  d.editor.path_variables.home_of = [](std::string_view) { return std::nullopt; };
  d.merge(kBase, kOurs, kTheirs);
  const std::string file = d.disk();
  const std::string sidecar = d.files().read("/w/inv.mag.conflicts.json").value();
  const std::string cell = d.cell();
  auto resolver = opened(shell::ConflictResolverModel::open_merge(d.editor, d.files(), "inv"));
  resolver.choose(0, Take::theirs);
  resolver.choose(1, Take::theirs);
  CHECK(resolver.save(*d.dispatcher).error().code == codes::kSyncBackup);
  CHECK(d.disk() == file);
  CHECK(d.files().read("/w/inv.mag.conflicts.json").value() == sidecar);
  CHECK(d.cell() == cell);

  const std::string other = mag("<< metal1 >>\nrect 0 0 5 5\n");
  d.paint("50 0 60 10");
  d.write("/w/inv.mag", other);
  shell::DiskChangeModel m(d.editor, d.files());
  m.on_save_result("inv", d.run("save"));
  shell::DiskChangeModel focus(d.editor, d.files());
  focus.on_focus();  // the same change, found before a save
  REQUIRE(focus.prompt());
  CHECK_FALSE(focus.keep_mine(*d.dispatcher).ok());
  CHECK(focus.prompt());
  CHECK_FALSE(m.keep_mine(*d.dispatcher).ok());
  CHECK(d.disk() == other);
  CHECK(d.modified());
  REQUIRE(m.prompt());  // still to be answered
  CHECK(m.prompt()->on_save);
  CHECK(Session::texts(d.run("save"), codes::kSyncChanged).size() == 1);  // and the next save still refuses
}

TEST_CASE("a sync resolution keeps the file it replaces", SYNC_TAGS) {
  Desk d;
  const std::string mine = mag("<< metal1 >>\nrect 0 0 10 10\n");
  d.open(mine);
  d.write("/versions/7", mag("<< metal1 >>\nrect 0 0 20 10\n"));
  d.versions->conflicts = {{"7", "iPad", 0, "/versions/7"}};
  auto m = opened(shell::ConflictResolverModel::open_sync(d.editor, d.files(), "inv", d.versions->conflicts.front()));
  m.choose(0, Take::theirs);
  const auto saved = m.save(*d.dispatcher);
  REQUIRE(saved.ok());
  REQUIRE(d.kept().size() == 1);
  CHECK(saved.value() == "Saved inv; the sync conflict is resolved. The file it replaced is kept as " + d.kept().front());
  CHECK(d.files().read(d.kept().front()).value() == mine);
}

TEST_CASE("a read-only cell is not resolved over its file", GIT_TAGS) {
  Desk d;
  d.merge(kBase, kOurs, kTheirs);
  auto m = opened(shell::ConflictResolverModel::open_merge(d.editor, d.files(), "inv"));
  m.choose(0, Take::theirs);
  m.choose(1, Take::theirs);
  const std::string before = d.disk();
  d.editor.cells.find("inv")->flags().no_edit = true;
  CHECK(m.save(*d.dispatcher).error().code == codes::kMergeWrite);
  CHECK(d.disk() == before);
  CHECK(d.kept().empty());
}

TEST_CASE("a cell use locked meanwhile stops a resolution", SYNC_TAGS) {
  Desk d;
  d.write("/w/leaf.mag", mag("<< metal1 >>\nrect 0 0 5 5\n"));
  const std::string use = "use leaf leaf_0\ntimestamp 100\ntransform 1 0 40 0 1 0\nbox 0 0 5 5\n";
  d.open(mag(use + "<< metal1 >>\nrect 0 0 10 10\n"));
  d.write("/versions/7", mag(use + "<< metal1 >>\nrect 0 0 20 10\n"));
  d.versions->conflicts = {{"7", "iPad", 0, "/versions/7"}};
  auto m = opened(shell::ConflictResolverModel::open_sync(d.editor, d.files(), "inv", d.versions->conflicts.front()));
  m.choose(0, Take::theirs);
  const std::string before = d.disk();
  auto& uses = d.editor.cells.find("inv")->uses();
  REQUIRE(uses.size() == 1);
  hefesto::db::set_use_locked(*uses.front(), true);
  CHECK(m.save(*d.dispatcher).error().code == codes::kMergeUnresolved);
  CHECK(d.disk() == before);
}

TEST_CASE("areas DRC marks meanwhile do not stop a resolution", GIT_TAGS) {
  Desk d;
  d.merge(kBase, kOurs, kTheirs);
  auto m = opened(shell::ConflictResolverModel::open_merge(d.editor, d.files(), "inv"));
  m.choose(0, Take::theirs);
  m.choose(1, Take::theirs);
  const std::string before = d.cell();
  hefesto::drc::check_this(d.editor, *d.editor.cells.find("inv"), hefesto::db::Rect{0, 0, 30, 30});
  REQUIRE(d.cell() != before);
  CHECK(m.save(*d.dispatcher).ok());
}

TEST_CASE("several changed cells are asked about one after the other", SYNC_TAGS) {
  Desk d;
  d.write("/w/b.mag", mag(""));
  REQUIRE(d.run("load /w/b").ok());
  d.open(mag(""));
  shell::DiskChangeModel m(d.editor, d.files());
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

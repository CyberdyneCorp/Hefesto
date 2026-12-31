// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The compare dialog, the comparison session and the Changes panel as view
// models (capability hefesto-collaboration-and-diff "Visual diff" and
// "Git-friendly workflow"; openspec/changes/m10-diff-collab tasks 11.2,
// 11.4, 11.5; board CollabCompare.dc.html).

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "collab_fixture.hpp"
#include "fake_versions.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/snapshot/cell_text.hpp"
#include "hefesto/shell/collab_compare_model.hpp"

namespace collab = hefesto::collab;
namespace diag = hefesto::diag;
namespace shell = hefesto::shell;
using collab::test::FakeVersions;
using collab::test::mag;
using collab::test::Session;
using shell::CompareArea;
using shell::CompareSource;

#define VISUAL_TAGS "[cap:hefesto-collaboration-and-diff][req:Visual diff]"
#define GIT_TAGS "[cap:hefesto-collaboration-and-diff][req:Git-friendly workflow]"

namespace {

class FakeGit final : public collab::GitService {
 public:
  diag::Outcome<std::string> version() override {
    return usable ? diag::Outcome<std::string>{std::string{"2.43.0"}}
                  : diag::make(collab::codes::kGitVersion, "git 2.20 is older than 2.25");
  }
  diag::Outcome<collab::GitFile> locate(const std::string& path) override { return collab::GitFile{"/w", path.substr(3)}; }
  diag::Outcome<std::vector<collab::GitCommit>> log(const collab::GitFile&, std::size_t max) override {
    asked = max;
    return std::vector<collab::GitCommit>{{std::string(40, 'b'), "Ada", "2026-12-22T10:00:00Z", "Move inv_0"},
                                          {std::string(40, 'a'), "Ada", "2026-12-20T10:00:00Z", "Initial"}};
  }
  diag::Outcome<std::string> show(const std::string& revision, const collab::GitFile&) override {
    return files.at(revision);
  }
  bool usable = true;
  std::size_t asked = 0;
  std::map<std::string, std::string> files;
};

std::string leaf(int x, int y) {
  // The child's own timestamp: a different one marks its area for DRC, which
  // `load` keeps as checkpaint and `diff` reports (Q-COLLAB-30).
  return "use leaf inv_0 /w\ntimestamp 100\ntransform 1 0 " + std::to_string(x) + " 0 1 " + std::to_string(y) +
         "\nbox 0 0 15 20\n";
}

/// The rectangles under `<< metal1 >>`.
std::string metal1(const std::string& text) {
  const std::size_t from = text.find("<< metal1 >>");
  return from == std::string::npos ? std::string{} : text.substr(from, text.find("<<", from + 2) - from);
}

/// The board's example: metal1 moved right by half, inv_0 moved by one.
struct Desk : Session {
  std::shared_ptr<FakeGit> git = std::make_shared<FakeGit>();
  FakeVersions* versions = nullptr;
  Desk() {
    editor.cell_session.host = hefesto::cell::make_memory_file_host(files(), "/w");
    auto service = std::make_unique<FakeVersions>(files());
    versions = service.get();
    editor.cell_session.disk.service = std::move(service);
    editor.collab.git = git;
    editor.collab.keep_comparison = true;
    write("/w/leaf.mag", mag("<< metal2 >>\nrect 0 0 15 20\n"));
    write("/w/inv.mag", mag("<< metal1 >>\nrect 0 0 10 10\n" + leaf(0, 20)));
    write("/w/new.mag", mag("<< metal1 >>\nrect 5 0 15 10\n" + leaf(1, 20)));
    REQUIRE(run("load /w/inv").ok());
  }
  std::unique_ptr<shell::CompareSession> compare(const std::string& line) {
    const auto r = run(line, hefesto::cmd::Origin::gui);
    REQUIRE(r.ok());
    REQUIRE(editor.collab.comparison != nullptr);
    return std::make_unique<shell::CompareSession>(editor.collab.comparison, editor.technology);
  }
};

std::vector<std::string> texts(const std::vector<shell::ChangeRow>& rows) {
  std::vector<std::string> out;
  for (const auto& r : rows) {
    out.push_back(std::string(static_cast<std::size_t>(r.depth), ' ') + r.glyph + r.text +
                  (r.count ? " (" + std::to_string(*r.count) + ")" : "") +
                  (r.region ? " R" + std::to_string(*r.region + 1) : ""));
  }
  return out;
}

}  // namespace

TEST_CASE("the compare dialog offers the sources that can be used", GIT_TAGS) {
  Desk d;
  shell::CompareDialogModel m(d.editor, "inv");
  std::vector<std::string> rows;
  for (const auto& row : m.sources()) {
    rows.push_back(row.label + (row.enabled ? "" : " off: " + row.note));
  }
  CHECK(rows == std::vector<std::string>{"Saved version", "File…", "Git revision", "Conflict version off: none"});
  CHECK(m.title() == "Compare inv");
  CHECK(m.side_b() == "inv (edit state)");
  CHECK(m.command() == "diff -scope cell saved:inv inv");
  m.choose(CompareSource::conflict);  // disabled: nothing changes
  CHECK(m.source() == CompareSource::saved);

  m.choose(CompareSource::revision);
  CHECK_FALSE(m.can_compare());  // no revision chosen yet
  REQUIRE(m.revisions().size() == 2);
  CHECK(d.git->asked == 50);
  m.select_revision(1);
  m.set_scope(collab::Scope::hier);
  m.set_metadata(true);
  CHECK(m.command() == "diff -scope hier -metadata git:aaaaaaaaaaaa:inv.mag inv");

  m.choose(CompareSource::file);
  CHECK_FALSE(m.can_compare());
  m.set_file("/w/a b[exit].mag");
  // The path is one word, whatever it holds.
  const std::string line = m.command();
  CHECK(line.find("{/w/a b[exit].mag}") != std::string::npos);

  // Without a usable git the source is absent and the note says why.
  d.git->usable = false;
  shell::CompareDialogModel old(d.editor, "inv");
  CHECK(old.sources().size() == 3);
  CHECK(old.git_note() == "git 2.20 is older than 2.25");
  d.editor.collab.git = nullptr;
  CHECK(shell::CompareDialogModel(d.editor, "inv").sources().size() == 3);
}

TEST_CASE("the dialog's git command runs and compares that revision", GIT_TAGS) {
  Desk d;
  d.git->files["aaaaaaaaaaaa"] = mag("<< metal1 >>\nrect 0 0 4 4\n" + leaf(0, 20));
  shell::CompareDialogModel m(d.editor, "inv");
  m.choose(CompareSource::revision);
  (void)m.revisions();
  m.select_revision(1);
  const auto s = d.compare(m.command());
  CHECK(s->comparison().a.label == "git:aaaaaaaaaaaa:inv.mag");
  CHECK(s->has_differences());
}

TEST_CASE("Step through changes", VISUAL_TAGS) {
  Desk d;
  const auto s = d.compare("diff inv /w/new.mag");
  CHECK(s->region_text() == "Region – of 3");
  auto step = s->next();
  REQUIRE(step);
  CHECK(step->region_box == CompareArea{0, 20, 16, 40});
  step = s->next();
  REQUIRE(step);
  CHECK(step->region == 1);
  CHECK(step->region_box == CompareArea{0, 0, 5, 10});
  CHECK(step->view == CompareArea{-0.5, -1, 5.5, 11});
  CHECK(step->text == "Region 2 of 3 · (0,0)–(5,10) · metal1 removed");
  CHECK(s->next()->text == "Region 3 of 3 · (10,0)–(15,10) · metal1 added");
  CHECK(s->next()->region == 0);  // wraps
  CHECK(s->previous()->region == 2);
  std::vector<std::string> chips;
  for (const auto& c : s->counts()) {
    chips.push_back(c.accessibility);
  }
  CHECK(chips == std::vector<std::string>{"Paint, 2 changes", "Instances, 1 change", "Labels, no changes",
                                          "Properties, no changes", "Elements, no changes", "Cells, no changes"});
}

TEST_CASE("Region order", VISUAL_TAGS) {
  Desk d;
  d.write("/w/a.mag", mag(""));
  d.write("/w/b.mag", mag("<< metal1 >>\nrect 0 0 10 10\nrect 40 50 50 60\nrect 0 50 10 60\n"));
  const auto s = d.compare("diff /w/a.mag /w/b.mag");
  CHECK(s->next()->region_box == CompareArea{0, 50, 10, 60});
  CHECK(s->next()->region_box == CompareArea{40, 50, 50, 60});
  CHECK(s->next()->region_box == CompareArea{0, 0, 10, 10});
}

TEST_CASE("no layout difference opens no overlay", VISUAL_TAGS) {
  Desk d;
  const auto s = d.compare("diff saved:inv inv");
  CHECK_FALSE(s->has_differences());
  CHECK(s->no_difference_text() == "● No layout differences between saved:inv and inv");
  CHECK_FALSE(s->next());
  CHECK_FALSE(s->previous());
}

TEST_CASE("Comparison does not touch the edit session", VISUAL_TAGS) {
  Desk d;
  REQUIRE(d.run("box 50 0 60 10").ok());
  REQUIRE(d.run("paint metal1").ok());
  hefesto::db::CellDef* inv = d.editor.cells.find("inv");
  const std::string before = collab::write_cell_text(d.editor, *inv);
  const std::string history = d.editor.undo.print(1000, true);
  const std::size_t steps = d.editor.undo.step_count();
  const std::size_t cells = [&] {
    std::size_t n = 0;
    d.editor.cells.for_each([&](hefesto::db::CellDef&) { ++n; });
    return n;
  }();

  const auto s = d.compare("diff -scope hier saved:inv inv");
  CHECK_FALSE(s->showing_a());
  CHECK(s->editing_enabled());
  s->show_a(true);
  CHECK_FALSE(s->editing_enabled());
  const auto a = s->session(true);
  if (!a.ok()) {
    FAIL(a.error().text);
  }
  // A is the saved file, in a cell table of its own, and read-only.
  hefesto::db::CellDef* old = a.value()->cells.find("inv");
  REQUIRE(old != nullptr);
  CHECK(old != inv);
  CHECK(old->flags().no_edit);
  CHECK(a.value()->edit_cell == nullptr);
  CHECK(collab::write_cell_text(*a.value(), *old).find("rect 50 0") == std::string::npos);
  REQUIRE(a.value()->cells.find("leaf") != nullptr);  // hier: the children too
  CHECK(a.value()->cells.find("leaf")->flags().available);

  // The edit session kept its cell, its changes and its undo history.
  CHECK(d.editor.cells.find("inv") == inv);
  CHECK(inv->flags().modified);
  CHECK(collab::write_cell_text(d.editor, *inv) == before);
  CHECK(d.editor.undo.step_count() == steps);
  CHECK(d.editor.undo.print(1000, true) == history);
  std::size_t after = 0;
  d.editor.cells.for_each([&](hefesto::db::CellDef&) { ++after; });
  CHECK(after == cells);
  CHECK(metal1(before).find("rect 50 0") != std::string::npos);
  REQUIRE(d.run("undo").ok());
  CHECK(metal1(collab::write_cell_text(d.editor, *inv)).find("rect 50 0") == std::string::npos);
}

TEST_CASE("a swipe toggles A and B", VISUAL_TAGS) {
  Desk d;
  const auto s = d.compare("diff inv /w/new.mag");
  (void)s->next();
  s->swipe();
  CHECK(s->showing_a());
  s->swipe();
  CHECK_FALSE(s->showing_a());
  CHECK(s->region() == 0);  // the region stays
}

TEST_CASE("the Changes panel lists every change with its region", VISUAL_TAGS) {
  Desk d;
  const auto s = d.compare("diff inv /w/new.mag");
  shell::ChangesTree tree(*s);
  CHECK(texts(tree.rows()) == std::vector<std::string>{"~inv", " Paint (2)", "  +metal1 (10,0)–(15,10) R3",
                                                       "  −metal1 (0,0)–(5,10) R2", " Instances (1)",
                                                       "  ~inv_0 +1,0 R1"});
  CHECK(tree.rows()[3].accessibility == "metal1 removed (0,0)–(5,10), region 2");
  const auto step = tree.select("inv/paint/1");
  REQUIRE(step);
  CHECK(step->region == 1);
  CHECK(s->region() == 1);
  CHECK(s->next()->region == 2);  // Next goes on from there
  CHECK_FALSE(tree.select("inv/paint"));

  tree.set_filter("INV_");
  CHECK(texts(tree.rows()) == std::vector<std::string>{"~inv", " Paint (2)", " Instances (1)", "  ~inv_0 +1,0 R1"});
  tree.set_filter("");
  tree.set_expanded("inv/paint", false);
  CHECK(tree.rows().size() == 4);
  tree.set_expanded("inv", false);
  CHECK(tree.rows().size() == 1);
}

TEST_CASE("a change whose box lies in another region's box keeps its own region", VISUAL_TAGS) {
  Desk d;
  d.write("/w/a.mag", mag(""));
  // A frame, and a square inside it that does not touch it.
  d.write("/w/b.mag", mag("<< metal1 >>\nrect 0 0 30 2\nrect 0 28 30 30\nrect 0 2 2 28\nrect 28 2 30 28\n"
                          "<< metal2 >>\nrect 10 10 20 20\n"));
  const auto s = d.compare("diff /w/a.mag /w/b.mag");
  REQUIRE(s->shown()->regions.size() == 2);
  for (const auto& row : shell::ChangesTree(*s).rows()) {
    if (row.depth == 2) {
      INFO(row.text);
      CHECK(row.region == (row.text.starts_with("metal2") ? 1U : 0U));
    }
  }
}

TEST_CASE("a hier comparison lists cells and steps in the one chosen", VISUAL_TAGS) {
  Desk d;
  d.write("/w/x/leaf.mag", mag("<< metal2 >>\nrect 0 0 15 10\n"));
  d.write("/w/x/inv.mag", mag("<< metal1 >>\nrect 0 0 10 10\nuse leaf inv_0\ntransform 1 0 0 0 1 20\nbox 0 0 15 20\n"));
  d.write("/w/y/leaf.mag", mag("<< metal2 >>\nrect 0 0 15 20\n"));
  d.write("/w/y/inv.mag", mag("<< metal1 >>\nrect 0 0 10 10\nuse leaf inv_0\ntransform 1 0 0 0 1 20\nbox 0 0 15 20\n"));
  const auto s = d.compare("diff -scope hier /w/x/inv.mag /w/y/inv.mag");
  shell::ChangesTree tree(*s);
  CHECK(texts(tree.rows()) == std::vector<std::string>{"~leaf", " Paint (1)", "  +metal2 (0,10)–(15,20) R1"});
  REQUIRE(tree.select("leaf/paint/0"));
  CHECK(s->shown()->name == "leaf");
}

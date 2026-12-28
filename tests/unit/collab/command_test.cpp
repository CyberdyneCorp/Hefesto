// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The collab scaffold and the `diff` command (capability
// hefesto-collaboration-and-diff "Structural layout diff", output;
// Q-COLLAB-8; openspec/changes/m10-diff-collab tasks 2.1, 2.2, 4.7).

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <string>
#include <string_view>
#include <vector>

#include "collab_fixture.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/mask/gen/progress.hpp"
#include "hefesto/mask/session.hpp"
#include "hefesto/ui/state.hpp"

namespace collab = hefesto::collab;
namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
using collab::test::mag;
using collab::test::Session;

#define CMD_TAGS "[cap:hefesto-collaboration-and-diff][req:Structural layout diff]"

TEST_CASE("the collab area and its not-implemented code", "[m10-diff-collab-scaffold]") {
  const auto area = diag::find_code_area("collab");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "COLLAB");
  CHECK(diag::find_code("CORE-NOTIMPL-016").has_value());
  CHECK(diag::find_code("COLLAB-LIMIT-007").has_value());
  // Round R2 landed merge3(): it no longer answers the not-implemented
  // code (an empty side is a read error).
  const auto tech = collab::test::tiny_tech();
  const auto merged = collab::merge3("", "", "", tech.get(), {});
  REQUIRE_FALSE(merged.ok());
  CHECK(merged.error().code == collab::codes::kMergeRead);
}

TEST_CASE("diff is registered with help", "[m10-diff-collab-scaffold]" CMD_TAGS) {
  Session s;
  REQUIRE(s.registry.find("diff") != nullptr);
  CHECK(s.registry.find("diff")->synopsis.starts_with("diff [-scope cell|hier|flat]"));
  const auto help = s.run("help diff");
  CHECK(help.ok());
}

TEST_CASE("registering diff makes no typed abbreviation ambiguous",
          "[m10-diff-collab-scaffold][cap:ui-command-dispatch][req:Command name lookup]") {
  // Q-COLLAB-8: every prefix of `diff` resolves as it did before `diff`
  // was registered, unless it found nothing before.
  for (const bool compat : {true, false}) {
    Session with;
    Session without;
    REQUIRE(without.registry.remove("diff", "layout"));
    with.project.compat.magic_compat = compat;
    without.project.compat.magic_compat = compat;
    for (const char* word : {"d", "di", "dif", "D", "Di", "DIF"}) {
      INFO(word << " magic-compat " << compat);
      const auto before = without.registry.resolve(word, "layout");
      const auto after = with.registry.resolve(word, "layout");
      if (before.status == cmd::LookupStatus::found) {
        REQUIRE(after.status == cmd::LookupStatus::found);
        CHECK(after.spec->name == before.spec->name);
      }
      const auto typed_before = without.run(word, cmd::Origin::gui);
      const auto typed_after = with.run(word, cmd::Origin::gui);
      if (before.status != cmd::LookupStatus::not_found) {
        CHECK(typed_before.ok() == typed_after.ok());
      }
    }
  }
}

TEST_CASE("diff compares two cell files and returns the report", CMD_TAGS) {
  for (const bool compat : {true, false}) {
    Session s;
    s.project.compat.magic_compat = compat;
    s.write("/w/a.mag", mag("<< metal1 >>\nrect 0 0 10 10\n"));
    s.write("/w/b.mag", mag("<< metal1 >>\nrect 5 0 15 10\n"));
    const auto r = s.run("diff -json /w/report.json /w/a.mag /w/b.mag");
    REQUIRE(r.ok());
    CHECK(Session::texts(r, collab::codes::kDiffReport) ==
          std::vector<std::string>{"a: paint added metal1 10 0 15 10\na: paint removed metal1 0 0 5 10"});
    const auto json = s.files().read("/w/report.json");
    REQUIRE(json.ok());
    CHECK(json.value().starts_with("{\n  \"schema\": 1,\n  \"scope\": \"cell\","));
    // The Tcl value: a dict-compatible list in the JSON order.
    CHECK(r.value.to_string().starts_with("schema 1 scope cell scale {1 1} a /w/a.mag b /w/b.mag truncated 0 cells"));
  }
}

TEST_CASE("diff with one side compares a file with the loaded cell", CMD_TAGS) {
  Session s;
  s.write("/w/c.mag", mag("<< metal1 >>\nrect 0 0 10 10\n"));
  REQUIRE(s.run("load /w/c").ok());
  const auto same = s.run("diff saved:c");
  REQUIRE(same.ok());
  CHECK(Session::texts(same, collab::codes::kDiffReport).empty());
  s.write("/w/other/c.mag", mag("<< metal1 >>\nrect 0 0 10 12\n"));
  const auto one = s.run("diff /w/other/c.mag");
  REQUIRE(one.ok());
  CHECK(Session::texts(one, collab::codes::kDiffReport) == std::vector<std::string>{"c: paint removed metal1 0 10 10 12"});
  const auto two = s.run("diff c /w/other/c.mag");
  REQUIRE(two.ok());
  CHECK(Session::texts(two, collab::codes::kDiffReport) == std::vector<std::string>{"c: paint added metal1 0 10 10 12"});
  // Comparing does not touch the loaded cell.
  CHECK_FALSE(s.editor.cells.find("c")->flags().modified);
}

TEST_CASE("diff usage errors and unavailable sides", CMD_TAGS) {
  for (const bool compat : {true, false}) {
    Session s;
    s.project.compat.magic_compat = compat;
    const auto none = s.run("diff");
    REQUIRE_FALSE(none.ok());
    CHECK(none.diagnostics.back().code == collab::codes::kDiffUsage);
    const auto scope = s.run("diff -scope wide a b");
    CHECK(scope.diagnostics.back().code == collab::codes::kDiffUsage);
    const auto missing = s.run("diff /w/none.mag /w/other.mag");
    CHECK(missing.diagnostics.back().code == collab::codes::kDiffSide);
    const auto git = s.run("diff git:HEAD:inv.mag inv");
    CHECK(git.diagnostics.back().code == collab::codes::kGitUnavailable);
    const auto saved = s.run("diff saved:nothing");
    CHECK(saved.diagnostics.back().code == collab::codes::kDiffSide);
  }
}

TEST_CASE("diff -scope hier reads children next to the parent file", CMD_TAGS) {
  Session s;
  s.write("/w/a/top.mag", mag("use mid mid_0\ntransform 1 0 0 0 1 0\nbox 0 0 4 4\n"));
  s.write("/w/a/mid.mag", mag("<< metal1 >>\nrect 0 0 4 4\n"));
  s.write("/w/b/top.mag", mag("use mid mid_0 lib\ntransform 1 0 0 0 1 0\nbox 0 0 4 4\n"));
  s.write("/w/b/lib/mid.mag", mag("<< metal2 >>\nrect 0 0 4 4\n"));
  const auto r = s.run("diff -scope hier /w/a/top.mag /w/b/top.mag");
  REQUIRE(r.ok());
  CHECK(Session::texts(r, collab::codes::kDiffReport) ==
        std::vector<std::string>{"mid: paint removed metal1 0 0 4 4\nmid: paint added metal2 0 0 4 4"});
}

TEST_CASE("diff runs in the session's job host with progress and cancellation", CMD_TAGS) {
  // Task 4.7, design D6/D14: like the other long commands, `diff` runs in
  // the job host when the session has one (the desktop's progress card),
  // which ticks while the engine works and may cancel it.
  for (const bool compat : {true, false}) {
    Session s;
    s.project.compat.magic_compat = compat;
    s.write("/w/a.mag", mag("<< metal1 >>\nrect 0 0 10 10\n<< metal2 >>\nrect 0 0 4 4\n"));
    s.write("/w/b.mag", mag("<< metal1 >>\nrect 5 0 15 10\n"));
    std::atomic<bool> stop{false};
    int ticks = 0;
    std::vector<std::string> labels;
    s.editor.mask.write_host = [&](std::string_view label, const hefesto::mask::ProgressWork& work) {
      labels.emplace_back(label);
      hefesto::mask::Progress progress;
      progress.cancel = &stop;
      progress.tick = [&] { ++ticks; };
      return work(&progress);
    };
    const auto ran = s.run("diff /w/a.mag /w/b.mag");
    REQUIRE(ran.ok());
    CHECK(labels == std::vector<std::string>{"diff /w/a.mag"});
    CHECK(ticks >= 2);  // per cell and per type
    CHECK(Session::texts(ran, collab::codes::kDiffReport).size() == 1);
    stop = true;
    const auto stopped = s.run("diff /w/a.mag /w/b.mag");
    REQUIRE_FALSE(stopped.ok());
    CHECK(stopped.diagnostics.back().code == collab::codes::kDiffCancelled);
    CHECK(Session::texts(stopped, collab::codes::kDiffReport).empty());
  }
}

TEST_CASE("Ctrl-C interrupts diff", CMD_TAGS) {
  Session s;
  s.write("/w/a.mag", mag("<< metal1 >>\nrect 0 0 10 10\n"));
  s.write("/w/b.mag", mag("<< metal1 >>\nrect 5 0 15 10\n"));
  (void)hefesto::ui::request_interrupt(s.editor);
  const auto r = s.run("diff /w/a.mag /w/b.mag");
  REQUIRE_FALSE(r.ok());
  CHECK(r.diagnostics.back().text == "[Interrupted]");
  CHECK(Session::texts(r, collab::codes::kDiffReport).empty());
  CHECK(s.run("diff /w/a.mag /w/b.mag").ok());  // the flag is cleared after the command
}

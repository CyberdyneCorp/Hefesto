// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Sign-off panel view model (openspec/changes/m13-tapeout-signoff
// tasks.md 16.1; design D15, Q-TAPEOUT-54, -68): one test per board state
// of docs/design/mockups/Signoff.dc.html that the view model owns.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/tapeout/signoff/view/panel_model.hpp"

namespace so = hefesto::tapeout::signoff;

namespace {

so::ItemResult item(std::string id, so::Result result, so::Severity severity = so::Severity::blocking) {
  so::ItemResult r;
  r.id = std::move(id);
  r.title = r.id;
  r.result = result;
  r.severity = severity;
  return r;
}

// The board's finished, not-ready run: a failing DRC item with markers, a
// KLayout deck item that is not-run, a stale LVS item and a lapsed waiver.
so::RunResult board_run() {
  so::RunResult run;
  run.run_id = "20261206T100000Z-abcdef012345";
  run.state = so::RunState::complete;
  run.items.push_back(item("top-cell", so::Result::pass));
  auto drc = item("magic-drc", so::Result::fail);
  for (int k = 0; k < 250; ++k) {
    drc.markers.push_back(so::Marker{"met1.1", "top", std::nullopt, so::Geometry{}});
  }
  run.items.push_back(drc);
  auto deck = item("klayout:sky130-feol", so::Result::not_run);
  deck.messages.push_back(so::Message{"TAPEOUT-SIGNOFF-301", "needs a desktop with KLayout", std::nullopt});
  run.items.push_back(deck);
  run.items.push_back(item("lvs", so::Result::pass));
  run.items.push_back(item("off-grid", so::Result::fail));
  run.items.push_back(item("antenna", so::Result::warning, so::Severity::warning));
  return run;
}

so::ChecklistProfile board_profile() {
  so::ChecklistProfile p;
  p.id = "generic-sky130";
  for (const char* id : {"top-cell", "magic-drc", "klayout:sky130-feol", "lvs", "off-grid", "antenna"}) {
    so::ItemSpec s;
    s.id = id;
    if (std::string_view{id}.starts_with("klayout:")) {
      s.deck = so::DeckSpec{"libs.tech/klayout/drc/sky130A_mr.drc", {}, {}};
    }
    p.checks.push_back(s);
  }
  p.checks[4].waivable = false;  // off-grid: enforced by the program
  return p;
}

const so::PanelRow& row(const so::SignoffPanelModel& m, std::string_view id) {
  for (const auto& r : m.rows()) {
    if (r.item == id) {
      return r;
    }
  }
  FAIL("no row " << id);
  return m.rows().front();
}

}  // namespace

TEST_CASE("idle panel: Run with the generic profile, no banners", "[cap:tapeout-signoff-checklist][req:Sign-off panel]") {
  so::SignoffPanelModel m;
  m.load(so::RunResult{}, board_profile(), so::WaiverEvaluation{}, {}, so::PanelContext{false, "gds/tt_um_example.gds", "signoff"});
  CHECK(m.rows().empty());
  CHECK_FALSE(m.banner().has_value());
  CHECK_FALSE(m.klayout_banner().has_value());
  const auto actions = m.actions();
  REQUIRE(actions.size() == 1);
  CHECK(actions[0].label == "Run");
  CHECK(actions[0].command == "signoff run -profile \"generic-sky130\" -out \"signoff\" \"gds/tt_um_example.gds\"");
  so::SignoffPanelModel no_file;
  no_file.load(so::RunResult{}, board_profile(), so::WaiverEvaluation{}, {}, so::PanelContext{});
  CHECK_FALSE(no_file.actions()[0].enabled);
}

TEST_CASE("running panel: progress and Cancel", "[cap:tapeout-signoff-checklist][req:Sign-off panel]") {
  so::SignoffPanelModel m;
  m.load(board_run(), board_profile(), so::WaiverEvaluation{}, {}, so::PanelContext{});
  m.set_progress("magic-drc", 14, 19);
  CHECK(m.progress() == "Item 14 of 19 · magic-drc");
  CHECK(m.actions().front().label == "Cancel");
}

TEST_CASE("finished, not-ready run: chips, notes, stale tag and the no-KLayout banner",
          "[cap:tapeout-signoff-checklist][req:Sign-off panel]") {
  so::WaiverEvaluation waivers;
  waivers.lapsed = {"0123456789abcdef"};
  waivers.lapsed_items = {"off-grid"};
  const std::vector<so::Staleness> stale = {so::Staleness::fresh, so::Staleness::fresh, so::Staleness::fresh,
                                            so::Staleness::stale_fingerprint, so::Staleness::fresh, so::Staleness::fresh};
  so::SignoffPanelModel m;
  m.load(board_run(), board_profile(), waivers, stale, so::PanelContext{});
  REQUIRE(m.rows().size() == 6);
  CHECK(row(m, "magic-drc").chip == so::Chip{"■", "fail"});
  CHECK(row(m, "magic-drc").note == "250 markers");
  CHECK(row(m, "magic-drc").severity_letter == "B");
  CHECK(row(m, "antenna").chip == so::Chip{"▲", "warning"});
  CHECK(row(m, "antenna").severity_letter == "W");
  CHECK(row(m, "klayout:sky130-feol").note == "needs KLayout");
  CHECK(row(m, "klayout:sky130-feol").chip == so::Chip{"○", "not run"});
  CHECK(row(m, "lvs").stale);
  CHECK(row(m, "off-grid").note == "waiver lapsed");
  const auto summary = m.summary();
  CHECK(summary.chip == so::Chip{"■", "Not ready"});
  CHECK(summary.stale == 1);
  CHECK(summary.blocking == 4);  // magic-drc, klayout deck, stale lvs, off-grid
  CHECK(m.klayout_banner() ==
        "klayout not found. 1 deck item needs a desktop with KLayout: klayout:sky130-feol. Set signoff.klayout_path, "
        "or attach a report produced elsewhere.");
}

TEST_CASE("Select an imported marker", "[cap:tapeout-signoff-checklist][req:Sign-off panel]") {
  so::SignoffPanelModel m;
  m.load(board_run(), board_profile(), so::WaiverEvaluation{}, {}, so::PanelContext{});
  m.select("magic-drc");
  CHECK(m.selected() == "magic-drc");
  CHECK(m.marker_count("magic-drc") == 250);
  CHECK(m.markers("magic-drc", 0, 100).size() == 100);  // virtualised pages
  CHECK(m.markers("magic-drc", 200, 100).size() == 50);
  CHECK(m.markers("magic-drc", 300, 10).empty());
  CHECK(m.markers("nope", 0, 10).empty());
}

TEST_CASE("waive and attach actions, with the refusal of an unwaivable item",
          "[cap:tapeout-signoff-checklist][req:Sign-off panel]") {
  so::SignoffPanelModel m;
  m.load(board_run(), board_profile(), so::WaiverEvaluation{}, {}, so::PanelContext{false, "top.gds", ""});
  m.select("magic-drc");
  auto actions = m.actions();
  REQUIRE(actions.size() == 4);
  CHECK(actions[1].label == "Waive item…");
  CHECK(actions[1].enabled);
  CHECK(actions[2].enabled);  // markers to waive
  CHECK_FALSE(actions[3].enabled);  // not a deck item
  m.select("off-grid");
  actions = m.actions();
  CHECK_FALSE(actions[1].enabled);
  CHECK(actions[1].reason == "off-grid cannot be waived: the program's precheck enforces it");
  m.select("klayout:sky130-feol");
  CHECK(m.actions()[3].enabled);
}

TEST_CASE("the open layout differs banner (Q-TAPEOUT-54)", "[cap:tapeout-signoff-checklist][req:Sign-off panel]") {
  so::SignoffPanelModel m;
  m.load(board_run(), board_profile(), so::WaiverEvaluation{}, {}, so::PanelContext{true, "top.gds", ""});
  CHECK(m.banner() == "The open layout differs from the signed-off file");
  CHECK_FALSE(row(m, "lvs").stale);  // the banner never marks results stale
}

TEST_CASE("an incomplete run and a waived failure", "[cap:tapeout-signoff-checklist][req:Sign-off panel]") {
  auto run = board_run();
  run.state = so::RunState::incomplete;
  so::WaiverEvaluation waivers;
  waivers.covered = {"magic-drc"};
  so::SignoffPanelModel m;
  m.load(run, board_profile(), waivers, {}, so::PanelContext{});
  CHECK(m.summary().chip == so::Chip{"○", "Incomplete"});
  CHECK(row(m, "magic-drc").waived);
  CHECK(row(m, "magic-drc").chip == so::Chip{"◆", "waived"});
}

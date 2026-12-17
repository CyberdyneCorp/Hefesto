// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Sign-off panel's marker overlay (openspec/changes/m13-tapeout-signoff
// tasks.md 16.3; design D15): marker rectangles, zoom-to-marker, the
// highlight of the selected marker, the window rule, and that the DRC
// overlay (the feedback client) is left as it was.
//
// Owner: SHELL (round 3).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/display/styles.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/signoff/view/marker_overlay.hpp"
#include "hefesto/tapeout/signoff/view/panel_model.hpp"
#include "hefesto/ui/line.hpp"

namespace so = hefesto::tapeout::signoff;
namespace db = hefesto::db;

namespace {

constexpr const char* kTag = "[cap:tapeout-signoff-checklist][req:Sign-off panel]";

so::Marker box_marker(std::string rule, std::int64_t x0, std::int64_t y0, std::int64_t x1, std::int64_t y1) {
  so::Marker m;
  m.rule = std::move(rule);
  m.cell = "top";
  m.geometry.kind = so::GeometryKind::box;
  m.geometry.points = {{x0, y0}, {x1, y1}};
  return m;
}

// A session with `cell` open in a layout window, as the sign-off session
// and the CLI have one.
struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher;

  explicit Session(const std::string& cell) {
    REQUIRE(hefesto::cmd::register_all_commands(registry));
    dispatcher = std::make_unique<hefesto::cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    REQUIRE(run("load " + cell));
    db::CellDef* root = editor.cells.find(cell);
    REQUIRE(root != nullptr);
    if (editor.windows.size() == 0) {
      REQUIRE(editor.windows.open_frame(root).ok());
    }
    dispatcher->set_default_point(db::Point{100, 100});
    REQUIRE(run("load " + cell));
  }

  bool run(const std::string& line) {
    for (const auto& r : hefesto::ui::run_command_line(*dispatcher, line, hefesto::cmd::Origin::script)) {
      if (!r.ok()) {
        return false;
      }
    }
    return true;
  }
};

}  // namespace

TEST_CASE("a marker converts from input database units to internal units", kTag) {
  // 0.01 um per internal unit (sky130's 10 nm grid scale in Magic units).
  const auto r = so::marker_rect(box_marker("M2.b", 1000, 2000, 1500, 2600), 0.01);
  REQUIRE(r.has_value());
  CHECK(*r == db::Rect{100, 200, 150, 260});
  so::Marker point = box_marker("p", 1000, 1000, 1000, 1000);
  point.geometry.points.resize(1);
  CHECK(so::marker_rect(point, 0.01) == db::Rect{100, 100, 101, 101});  // grown to one unit
  CHECK_FALSE(so::marker_rect(so::Marker{}, 0.01).has_value());
  CHECK_FALSE(so::marker_rect(box_marker("x", 0, 0, 1, 1), 0.0).has_value());
}

TEST_CASE("zoom to a marker is a box values and findbox zoom command", kTag) {
  CHECK(so::zoom_command(db::Rect{100, 200, 140, 260}) == "box values 85i 185i 155i 275i; findbox zoom");
  CHECK(so::zoom_command(db::Rect{0, 0, 1, 1}) == "box values -1i -1i 2i 2i; findbox zoom");
}

TEST_CASE("Select an imported marker: the canvas zooms to it and highlights it", kTag) {
  // GIVEN a run whose KLayout item imported a marker of rule M2.b, and the
  // open layout has the checked top cell.
  Session s{"top"};
  auto& editor = s.editor;
  const auto* window = editor.windows.current();
  REQUIRE(window != nullptr);
  REQUIRE(window->root() != nullptr);
  REQUIRE(window->root()->name() == "top");
  so::RunResult run;
  run.top = "top";
  run.state = so::RunState::complete;
  so::ItemResult deck;
  deck.id = "klayout:feol";
  deck.result = so::Result::fail;
  deck.markers = {box_marker("M1.a", 0, 0, 100, 100), box_marker("M2.b", 1000, 2000, 1500, 2600)};
  run.items.push_back(deck);
  so::SignoffPanelModel model;
  model.load(run, so::ChecklistProfile{}, so::WaiverEvaluation{}, {}, so::PanelContext{});
  model.select("klayout:feol");
  const auto markers = model.markers("klayout:feol", 0, model.marker_count("klayout:feol"));
  REQUIRE(markers.size() == 2);

  so::MarkerOverlay overlay;
  REQUIRE(overlay.install(editor.highlights));
  const auto names = editor.highlights.client_names();
  CHECK(std::find(names.begin(), names.end(), "feedback") != names.end());  // the DRC overlay's client stays
  CHECK(names.back() == "signoff-markers");
  CHECK(overlay.show(run.top, markers, 0.01).has_value());

  // WHEN the user selects the marker in the panel
  CHECK(overlay.select(1).has_value());
  REQUIRE(overlay.selected_area().has_value());
  CHECK(*overlay.selected_area() == db::Rect{100, 200, 150, 260});

  // THEN the canvas zooms to the marker ...
  REQUIRE(s.run(so::zoom_command(*overlay.selected_area())));
  const db::Rect view = editor.windows.current()->mapping().surface;
  CHECK(view.x0 <= 100);
  CHECK(view.y0 <= 200);
  CHECK(view.x1 >= 150);
  CHECK(view.y1 >= 260);

  // ... and highlights it: the client draws both markers, the selected one as a box.
  hefesto::display::HighlightScene scene;
  overlay.client()(hefesto::view::HighlightContext{editor, *editor.windows.current(), db::Rect{-10000, -10000, 10000, 10000}},
                   scene);
  REQUIRE(scene.items.size() == 2);
  CHECK(scene.items[0].shape == hefesto::display::HighlightShape::outline);
  CHECK(scene.items[1].shape == hefesto::display::HighlightShape::box);
  CHECK(scene.items[1].style == hefesto::display::kStyleMediumHighlights);
  CHECK(scene.items[1].rect == db::Rect{100, 200, 150, 260});
}

TEST_CASE("the marker overlay draws nothing on a window showing another cell", kTag) {
  Session s{"other"};
  auto& editor = s.editor;
  so::MarkerOverlay overlay;
  (void)overlay.show("top", std::vector<so::Marker>{box_marker("M1.a", 0, 0, 100, 100)}, 0.01, 0);
  hefesto::display::HighlightScene scene;
  overlay.client()(hefesto::view::HighlightContext{editor, *editor.windows.current(), db::Rect{-100, -100, 100, 100}},
                   scene);
  CHECK(scene.items.empty());
  CHECK(overlay.clear() == db::Rect{0, 0, 10, 10});
  CHECK(overlay.areas().empty());
  CHECK_FALSE(overlay.selected().has_value());
}

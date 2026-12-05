// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The layer toolbar and reorder dialog models (docs/design/mockups/M4-Managers.dc.html
// tiles 5 and 6; openspec/changes/m4-scripting task 10.4).

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include "hefesto/shell/toolbar_views.hpp"

using namespace hefesto;
using namespace hefesto::shell;

TEST_CASE("the layer palette's gestures issue the toolbar row commands",
          "[cap:ui-gui-managers][req:Layer toolbar]") {
  // Scenario "Paint from toolbar": middle click on poly in .layout1.
  CHECK(palette_command(".layout1", "poly", false, PaletteGesture::middle) ==
        std::optional<std::string>{".layout1 paint poly"});
  CHECK(palette_command("", "poly", false, PaletteGesture::click) == std::optional<std::string>{"see poly"});
  CHECK(palette_command("", "poly", false, PaletteGesture::right) == std::optional<std::string>{"see no poly"});
  CHECK(palette_command("", "poly", false, PaletteGesture::shift_middle) == std::optional<std::string>{"erase poly"});
  CHECK(palette_command("", "poly", false, PaletteGesture::key_s) ==
        std::optional<std::string>{"select more area poly"});
  CHECK(palette_command("", "poly", false, PaletteGesture::key_shift_s) ==
        std::optional<std::string>{"select less area poly"});
  CHECK(palette_command("", "poly", false, PaletteGesture::key_l) == std::optional<std::string>{"tech lock poly"});
  CHECK_FALSE(palette_command("", "poly", false, PaletteGesture::key_u));
  // A locked row binds only see and u.
  CHECK_FALSE(palette_command("", "fence", true, PaletteGesture::middle));
  CHECK(palette_command("", "fence", true, PaletteGesture::key_u) == std::optional<std::string>{"tech unlock fence"});
  CHECK(palette_command("", "fence", true, PaletteGesture::click) == std::optional<std::string>{"see fence"});
}

TEST_CASE("the palette follows the toolbar order", "[cap:ui-gui-managers][req:Layer toolbar]") {
  gui::ToolbarModel toolbar;
  toolbar.layers = {"errors", "labels", "subcell", "m1", "m2"};  // from `set current_toolbar {m1 m2}`
  const std::vector<std::string> names = {"poly", "m2", "ndiff", "m1"};
  CHECK(toolbar_order(names, toolbar) == std::vector<std::size_t>{3, 1, 0, 2});
}

TEST_CASE("the reorder dialog moves, groups and deletes layers",
          "[cap:ui-gui-managers][req:Toolbar order presets file]") {
  ReorderModel dialog({"locali", "metal1", "mcon", "poly", "ndiff"}, {"current_toolbar", "mine"});
  CHECK(dialog.presets() == std::vector<std::string>{"current_toolbar", "mine"});
  CHECK(dialog.rows().front() == ReorderRow{"locali", 1});
  CHECK(dialog.filtered("MET") == std::vector<std::size_t>{1});
  CHECK_FALSE(dialog.changed());

  CHECK(dialog.move(3, 0));  // poly to the top
  CHECK(dialog.layers() == std::vector<std::string>{"poly", "locali", "metal1", "mcon", "ndiff"});
  CHECK(dialog.selection() == std::set<std::size_t>{0});
  CHECK(dialog.changed());

  dialog.set_selection({2, 3});  // metal1 and mcon on one toolbar row
  CHECK(dialog.group_selected());
  const auto rows = dialog.rows();
  CHECK(rows[2] == ReorderRow{"metal1", 3});
  CHECK(rows[3] == ReorderRow{"mcon", 3});
  CHECK(rows[4] == ReorderRow{"ndiff", 4});

  dialog.set_selection({4});
  CHECK(dialog.delete_selected());
  CHECK(dialog.layers() == std::vector<std::string>{"poly", "locali", "metal1", "mcon"});
  CHECK_FALSE(dialog.delete_selected());  // nothing selected
}

// Gap G-3 (Raven #97), closed with the Raven v0.3.0 pin: the dialog's table
// selects several rows, and Group selected / Delete layer act on all of
// them through the search filter. Before it one row at a time was grouped
// with the row above it.
TEST_CASE("the reorder dialog groups and deletes several selected rows",
          "[cap:ui-gui-managers][req:Toolbar order presets file]") {
  ReorderModel dialog({"locali", "metal1", "mcon", "poly", "ndiff", "metal2"}, {"current_toolbar"});
  // Search "met" shows metal1 and metal2; both rows are selected.
  const std::vector<std::size_t> shown = dialog.filtered("met");
  REQUIRE(shown == std::vector<std::size_t>{1, 5});
  CHECK(reorder_selection(shown, {0, 1}) == std::set<std::size_t>{1, 5});
  CHECK(reorder_selection(shown, {-1, 1, 7}) == std::set<std::size_t>{5});  // out of the list: skipped
  dialog.set_selection(reorder_selection(shown, {0, 1}));
  CHECK(dialog.group_selection());
  CHECK(dialog.layers() == std::vector<std::string>{"locali", "metal1", "metal2", "mcon", "poly", "ndiff"});
  CHECK(dialog.rows()[2] == ReorderRow{"metal2", 2});
  // One selected row still joins the row above it.
  dialog.set_selection({4});
  CHECK(dialog.group_selection());
  CHECK(dialog.rows()[4] == ReorderRow{"poly", 3});
  dialog.set_selection({0});
  CHECK_FALSE(dialog.group_selection());  // nothing above the first row
  // Delete layer removes every selected row.
  dialog.set_selection(reorder_selection(dialog.filtered(""), {3, 5}));
  CHECK(dialog.delete_selected());
  CHECK(dialog.layers() == std::vector<std::string>{"locali", "metal1", "metal2", "poly"});
}

TEST_CASE("Save rewrites the presets file's current_toolbar line, as data",
          "[cap:ui-gui-managers][req:Toolbar order presets file]") {
  ReorderModel dialog({"m1", "m2"}, {"current_toolbar", "mine"});
  dialog.replace({"poly", "m1"});  // Load "mine"
  CHECK(dialog.saved_text("set current_toolbar {m1 m2}\nset mine {poly m1}\n") ==
        "set current_toolbar {poly m1}\nset mine {poly m1}\n");
  CHECK(dialog.saved_text("") == "set current_toolbar {poly m1}\n");  // no file yet
}

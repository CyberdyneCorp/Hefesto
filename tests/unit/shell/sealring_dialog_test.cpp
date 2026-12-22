// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Seal Ring dialog's view model (m13-tapeout-sealring task 11.1;
// capability tapeout-seal-ring "Seal Ring dialog", "Seal ring input
// limits"): fields, inline errors with the nearest valid size, Generate's
// enabled state, the command lines, "Replace?", the program-profile state
// (normal and Tiny Tapeout policies) and the preview cancelled by an edit.
// Headless: no window is opened.
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "../../../src/shell/desktop/src/sealring_dialog_model.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/shell/menu_bar_model.hpp"

namespace sr = hefesto::tapeout::sealring;
namespace shell = hefesto::shell;
namespace platform = hefesto::platform;

namespace {

shell::SealRingDialogInput input(std::string_view tech, bool tiny = false) {
  shell::SealRingDialogInput in;
  in.recipes = sr::recipes_for_name(tech);
  if (tiny) {
    in.policy = sr::ProgramSealPolicy{true, "Tiny Tapeout", std::nullopt};
  }
  in.boundary_width = sr::Decimal::microns(1000);
  in.boundary_height = sr::Decimal::microns(1000);
  in.folder = "out";
  return in;
}

}  // namespace

TEST_CASE("Preview follows the size", "[cap:tapeout-seal-ring][req:Seal Ring dialog]") {
  shell::SealRingDialogModel m{input("sky130A")};
  CHECK(m.width() == "1000");
  REQUIRE(m.generate_enabled());
  m.set_width("2000");
  auto job = m.start_preview();
  REQUIRE(job.has_value());
  const auto ring = job->run();
  REQUIRE(ring.ok());
  // sky130: W + 12 = 2012 µm by H + 12 = 1012 µm, in nm.
  CHECK(ring.value().outer == hefesto::db::Rect{0, 0, 2'012'000, 1'012'000});
  CHECK(ring.value().slot_pitch_nm == 25000);
  platform::MemoryFileSystem fs;
  CHECK(m.existing_outputs(fs).empty());  // the preview wrote nothing
}

TEST_CASE("Tiny Tapeout program", "[cap:tapeout-seal-ring][req:Seal Ring dialog]") {
  shell::SealRingDialogModel m{input("sky130A", true)};
  CHECK_FALSE(m.generation_offered());
  CHECK_FALSE(m.generate_enabled());
  CHECK(m.command_line().empty());
  CHECK(m.program_statement() ==
        "The Tiny Tapeout program supplies the seal ring (TAPEOUT-SEALRING-030); no ring is generated.");
  shell::SealRingDialogModel normal{input("sky130A")};
  CHECK(normal.generation_offered());
  CHECK(normal.program_statement().empty());
}

TEST_CASE("the dialog issues sealring generate and wrap lines", "[cap:tapeout-seal-ring][req:Seal Ring dialog]") {
  shell::SealRingDialogModel m{input("sky130A")};
  CHECK(m.command_line() == "sealring generate sky130A 1000 -dir out");
  m.set_width("2000");
  m.set_outer(true);
  CHECK(m.command_line() == "sealring generate sky130A 2000 1000 -outer -dir out");
  CHECK(m.command_line(true) == "sealring generate sky130A 2000 1000 -outer -dir out -force");
  m.set_folder("my ring");
  CHECK(m.command_line() == "sealring generate sky130A 2000 1000 -outer -dir {my ring}");
  // Wrap: one `sealring wrap` for the boundary (Q-TAPEOUT-74), outer off.
  m.set_wrap(true);
  CHECK(m.width() == "1000");
  CHECK_FALSE(m.outer());
  CHECK_FALSE(m.sizes_editable());
  CHECK(m.command_line() == "sealring wrap sky130A");
  shell::SealRingDialogModel ihp{input("ihp-sg13g2")};
  REQUIRE(ihp.separation_applies());
  CHECK_FALSE(ihp.outer_applies());
  ihp.set_height("1500");
  ihp.set_separation("5");
  CHECK(ihp.command_line() == "sealring generate ihp-sg13g2 1000 1500 -separation 5 -dir out");
  // Round 3 (task 6.4): the PCell is the default IHP ring; "Magic cell
  // assembly" (D10) asks for the generate_seal.py assembly.
  REQUIRE(ihp.magic_applies());
  CHECK_FALSE(m.magic_applies());
  ihp.set_magic(true);
  CHECK(ihp.command_line() == "sealring generate ihp-sg13g2 1000 1500 -separation 5 -magic -dir out");
}

TEST_CASE("every field error disables Generate", "[cap:tapeout-seal-ring][req:Seal Ring dialog]") {
  shell::SealRingDialogModel m{input("sky130A")};
  m.set_width("abc");
  REQUIRE(m.width_error().has_value());
  CHECK(m.width_error()->code == "TAPEOUT-SEALRING-003");
  CHECK_FALSE(m.generate_enabled());
  CHECK(m.command_line().empty());
  m.set_width("1000");
  m.set_height("-5");
  REQUIRE(m.height_error().has_value());
  CHECK(m.height_error()->text == "invalid size \"-5\": must be positive");
  m.set_height("20");
  REQUIRE(m.height_error().has_value());
  CHECK(m.height_error()->text.find("38 µm") != std::string::npos);
  m.set_height("1000");
  CHECK(m.generate_enabled());
  shell::SealRingDialogModel ihp{input("ihp-sg13g2")};
  ihp.set_separation("2000");
  REQUIRE(ihp.separation_error().has_value());
  CHECK(ihp.separation_error()->code == "TAPEOUT-SEALRING-040");
  CHECK_FALSE(ihp.generate_enabled());
}

TEST_CASE("Die too large offers the largest valid size", "[cap:tapeout-seal-ring][req:Seal ring input limits]") {
  shell::SealRingDialogModel m{input("sky130A")};
  m.set_height("60000");
  REQUIRE(m.height_error().has_value());
  CHECK(m.height_error()->code == "TAPEOUT-SEALRING-040");
  REQUIRE(m.height_error()->nearest.has_value());
  CHECK(*m.height_error()->nearest == "49988");
  m.accept_nearest_height();
  CHECK(m.height() == "49988");
  CHECK(m.generate_enabled());
}

TEST_CASE("an off-grid size is snapped as the command snaps it", "[cap:tapeout-seal-ring][req:Seal Ring dialog]") {
  shell::SealRingDialogModel m{input("sky130A")};
  m.set_width("1000.0049");
  REQUIRE(m.request().has_value());
  CHECK(m.request()->width.to_string() == "1000.005");
  CHECK(m.command_line() == "sealring generate sky130A 1000.005 1000 -dir out");
}

TEST_CASE("Replace lists the outputs that exist", "[cap:tapeout-seal-ring][req:Seal Ring dialog]") {
  platform::MemoryFileSystem fs;
  REQUIRE(fs.create_directories("out").ok());
  REQUIRE(fs.write_atomic("out/advSeal_6um_gen.mag", "x").ok());
  shell::SealRingDialogModel m{input("sky130A")};
  const auto existing = m.existing_outputs(fs);
  REQUIRE(existing.size() == 1);
  CHECK(existing[0] == platform::Path{"out/advSeal_6um_gen.mag"});
  shell::SealRingDialogModel ihp{input("ihp-sg13g2")};
  REQUIRE(fs.write_atomic("out/sealring_complete.mag", "x").ok());
  // Round 3 (task 6.4): the default IHP ring is the PCell's sealring.gds/.mag;
  // "Magic cell assembly" targets the assembly's cells.
  CHECK(ihp.existing_outputs(fs).empty());
  REQUIRE(fs.write_atomic("out/sealring.mag", "x").ok());
  CHECK(ihp.existing_outputs(fs).size() == 1);
  ihp.set_magic(true);
  const auto assembly = ihp.existing_outputs(fs);
  REQUIRE(assembly.size() == 1);
  CHECK(assembly[0] == platform::Path{"out/sealring_complete.mag"});
}

TEST_CASE("an edit cancels the preview in progress", "[cap:tapeout-seal-ring][req:Seal ring input limits]") {
  shell::SealRingDialogModel m{input("sky130A")};
  auto first = m.start_preview();
  REQUIRE(first.has_value());
  m.set_width("1500");
  CHECK(first->cancel->load());
  const auto stale = first->run();
  REQUIRE_FALSE(stale.ok());
  CHECK(stale.error().code == "UI-INTERRUPT-001");
  auto second = m.start_preview();
  REQUIRE(second.has_value());
  CHECK(second->run().ok());
  m.set_width("bad");
  CHECK_FALSE(m.start_preview().has_value());  // invalid: the view keeps the last ring, stale
}

TEST_CASE("Tapeout > Seal Ring… creates the Tapeout menu once", "[cap:tapeout-seal-ring][req:Seal Ring dialog]") {
  // Round 3 (task 11.2, design D10): the Hefesto-native Tapeout menu is
  // created by its first item, as the last menu before the PDK divider
  // (Q-TAPEOUT-304: the toolkit menus stay after the divider); the item is
  // not repeated.
  shell::MenuBarView view;
  shell::MenuBarMenu file;
  file.title = "File";
  view.menus.push_back(file);
  shell::MenuBarMenu devices;
  devices.title = "Devices 1";
  devices.pdk = true;
  view.menus.push_back(devices);
  view.divider = 1;
  shell::add_tapeout_menu_item(view, shell::kSealRingLabel, shell::kSealRingScript);
  shell::add_tapeout_menu_item(view, shell::kSealRingLabel, shell::kSealRingScript);
  REQUIRE(view.menus.size() == 3);
  CHECK(view.divider == 2);
  const shell::MenuBarMenu& tapeout = view.menus[1];
  CHECK(tapeout.title == "Tapeout");
  CHECK(view.menus.back().title == "Devices 1");
  REQUIRE(tapeout.items.size() == 1);
  CHECK(tapeout.items[0].label == "Seal Ring…");
  CHECK(tapeout.items[0].script == "hefesto::sealring_dialog");
  // Another tapeout change's item joins the same menu.
  shell::add_tapeout_menu_item(view, "Fill…", "hefesto::fill_dialog");
  CHECK(view.menus.size() == 3);
  CHECK(view.menus[1].items.size() == 2);
}

// Regression (review of round 3): a preview of an older edit that finished
// after the current edit's overwrote it, and sync() then dropped it, so the
// current preview never showed until the next edit.
TEST_CASE("a late preview of an older edit never replaces the current one",
          "[cap:tapeout-seal-ring][req:Seal Ring dialog]") {
  shell::SealRingPreviewSlot slot;
  sr::RingGeometry current;
  current.outer = hefesto::db::Rect{0, 0, 200, 200};
  sr::RingGeometry older;
  older.outer = hefesto::db::Rect{0, 0, 100, 100};
  slot.offer(2, current);
  slot.offer(1, older);  // finished late
  const auto taken = slot.take(2);
  REQUIRE(taken.has_value());
  CHECK(taken->outer == current.outer);
  CHECK_FALSE(slot.take(2).has_value());  // handed over once
  // A result for an older edit is not shown, and dropped.
  slot.offer(3, older);
  CHECK_FALSE(slot.take(4).has_value());
  slot.offer(4, current);
  CHECK(slot.take(4).has_value());
}

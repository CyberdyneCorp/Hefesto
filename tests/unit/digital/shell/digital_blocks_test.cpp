// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Blocks side panel, the Block Inspector and the Digital menu
// (openspec/changes/m10-digital-flow task 7.2; board docs/design/mockups/
// DigitalBlocks.dc.html pins 1, 2, 10; Q-DIGITAL-33), headless over a fake
// DigitalBlockService.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "fake_digital_service.hpp"
#include "hefesto/shell/digital_block_inspector_model.hpp"
#include "hefesto/shell/digital_blocks_model.hpp"
#include "hefesto/shell/digital_import_model.hpp"
#include "hefesto/shell/digital_menu.hpp"

using namespace hefesto::shell;
using namespace hefesto::shell::digital;
using hefesto::shell::digital::test::FakeDigitalService;
using hefesto::shell::digital::test::spm_summary;

namespace {

void four_blocks(FakeDigitalService& s) {
  BlockSummary ctrl = spm_summary();
  ctrl.name = "ctrl";
  ctrl.representation = Representation::abstract;
  ctrl.warnings = 1;
  BlockSummary sram = spm_summary();
  sram.name = "sram_1k";
  sram.representation = Representation::abstract;
  sram.has_gds = false;
  sram.warnings = 2;
  BlockSummary pll = spm_summary();
  pll.name = "gf_pll";
  pll.pdk = "gf180mcuD";
  pll.other_pdk = true;
  s.blocks = {spm_summary(), ctrl, sram, pll};
}

BlockDetail spm_detail() {
  BlockDetail d;
  d.summary = spm_summary();
  d.scl = "sky130_fd_sc_hd";
  d.source_kind = "run";
  d.run_tag = "RUN_2026-12-01_10-04-31";
  d.librelane_version = "3.0.17";
  d.halo = "2.5";
  const std::string hash(64, 'a');
  d.views = {{"gds", "", "gds/spm.gds", 4404019, "9f3c" + hash.substr(8) + "a1e0", false},
             {"lef", "", "lef/spm.lef", 38912, hash, false},
             {"def", "", "def/spm.def", 1153434, hash, false},
             {"lib", "*_tt_025C_1v80", "lib/__tt_025C_1v80/spm.lib", 2097152, hash, true},
             {"metrics", "", "metrics/metrics.json", 9216, hash, false}};
  d.pins = {{"VPWR", "inout", "power"}, {"VGND", "inout", "ground"}, {"clk", "input", "clock"},
            {"x[0]", "input", "signal"}, {"y", "output", "signal"}};
  d.checks = {{3, Severity::warning, "pnl declares module spm_top"}};
  d.metrics = {{"design__instance__count", "1892"}, {"timing__setup__ws", "3.21"}};
  return d;
}

}  // namespace

TEST_CASE("Blocks panel lists the indexed blocks with chip, PDK and warnings",
          "[cap:digital-flow-block-import][req:Block discovery and loading]") {
  FakeDigitalService s;
  four_blocks(s);
  DigitalBlocksModel m(s);
  m.refresh();
  REQUIRE(m.count() == 4);
  std::vector<std::string> names;
  for (const BlockRow& r : m.rows()) names.push_back(r.name);
  CHECK(names == std::vector<std::string>{"ctrl", "gf_pll", "spm", "sram_1k"});  // byte order
  const BlockRow& spm = m.rows()[2];
  CHECK(spm.chip == BlockChip{"full", ChipTone::accent});
  CHECK(spm.pdk == "sky130A");
  CHECK(spm.warnings.empty());
  CHECK(m.rows()[0].chip == BlockChip{"abstract", ChipTone::neutral});
  CHECK(m.rows()[0].warnings == "▲ 1");
  CHECK(m.rows()[3].chip == BlockChip{"abstract only", ChipTone::warning});
}

TEST_CASE("abstract-only and other-PDK blocks get banner lines and the other-PDK block is not placeable",
          "[cap:digital-flow-block-import][req:Block cell names and shared subcells]") {
  FakeDigitalService s;
  four_blocks(s);
  DigitalBlocksModel m(s);
  m.refresh();
  REQUIRE(m.banners().size() == 2);
  CHECK(m.banners()[0].starts_with("■ DIGITAL-BLOCK-017 gf_pll is for gf180mcuD"));
  CHECK(m.banners()[1].starts_with("▲ DIGITAL-BLOCK-004 sram_1k has no GDS view"));
  m.select("gf_pll");
  CHECK_FALSE(m.can_place());
  CHECK(m.representation_choices().empty());
  CHECK(m.rows()[1].chip.text == "■ other PDK");
  m.select("spm");
  CHECK(m.can_place());
}

TEST_CASE("representation switch is one core call echoed as `block representation`",
          "[cap:digital-flow-block-import][req:Abstract and full representations]") {
  FakeDigitalService s;
  four_blocks(s);
  DigitalBlocksModel m(s);
  m.refresh();
  m.select("spm");
  CHECK(m.representation_choices() == std::vector<Representation>{Representation::abstract});
  REQUIRE(m.switch_representation(Representation::abstract).ok);
  CHECK(m.last_command() == "block representation spm abstract");
  REQUIRE(s.representation_calls.size() == 1);
  CHECK(m.rows()[2].chip.text == "abstract");
  CHECK(m.selected() == std::optional<std::string>{"spm"});
  // An abstract-only block cannot switch to full (no GDS view).
  m.select("sram_1k");
  CHECK(m.representation_choices().empty());
  CHECK_FALSE(m.switch_representation(Representation::full).ok);
  CHECK(s.representation_calls.size() == 1);
}

TEST_CASE("inspector lists views with size and hash, signal and supply pins apart, checks and metrics",
          "[cap:digital-flow-block-import][req:Attached views]") {
  FakeDigitalService s;
  s.details["spm"] = spm_detail();
  DigitalBlockInspectorModel m(s);
  REQUIRE(m.show(std::string{"spm"}));
  REQUIRE(m.view());
  const InspectorView& v = *m.view();
  CHECK(v.title == "Block spm");
  CHECK(v.chip.text == "full");
  CHECK(v.fields[0] == InspectorField{"PDK", "sky130A · bdc9412b · sky130_fd_sc_hd"});
  CHECK(v.fields[1] == InspectorField{"Source", "run RUN_2026-12-01_10-04-31"});
  CHECK(v.fields[3] == InspectorField{"Halo", "2.5 µm"});
  REQUIRE(v.views.size() == 5);
  CHECK(v.views[0].size == "4.2 MiB");
  CHECK(v.views[0].hash == "9f3c…a1e0");
  CHECK_FALSE(v.views[0].attachment);
  CHECK(v.views[1].size == "38 KiB");
  CHECK(v.views[3].corner == "*_tt_025C_1v80");
  CHECK(v.views[3].attachment);
  CHECK(v.views[3].hash.starts_with("▲ "));
  CHECK(v.views[4].attachment);
  CHECK(v.has_def);
  REQUIRE(v.warnings.size() == 1);
  CHECK(v.warnings[0] ==
        "▲ DIGITAL-BLOCK-009 lib/__tt_025C_1v80/spm.lib: hash no longer matches the manifest");
  CHECK(v.checks == std::vector<std::string>{"▲ 3 pnl declares module spm_top"});
  CHECK(v.metrics[1] == InspectorField{"timing__setup__ws", "3.21"});
}

TEST_CASE("inspector buttons: Reveal file gives the stored path, Open DEF view opens the block's DEF",
          "[cap:digital-flow-block-import][req:DEF view inspection]") {
  FakeDigitalService s;
  s.details["spm"] = spm_detail();
  DigitalBlockInspectorModel m(s);
  CHECK(m.reveal_path(0).empty());  // nothing shown
  CHECK_FALSE(m.open_def().ok);
  REQUIRE(m.show(std::string{"spm"}));
  CHECK(m.reveal_path(3) == "/p/blocks/spm/" + m.view()->views[3].path);
  CHECK(m.reveal_path(99).empty());
  CHECK(m.open_def().ok);
  CHECK(s.def_views == std::vector<std::string>{"spm"});
  BlockDetail no_def = spm_detail();
  no_def.views.erase(std::remove_if(no_def.views.begin(), no_def.views.end(),
                                    [](const ViewFile& v) { return v.view == "def"; }),
                     no_def.views.end());
  s.details["nodef"] = no_def;
  REQUIRE(m.show(std::string{"nodef"}));
  const ServiceResult refused = m.open_def();
  CHECK_FALSE(refused.ok);
  CHECK(refused.findings[0].code == "DIGITAL-BLOCK-002");
  CHECK(s.def_views.size() == 1);
}

TEST_CASE("inspector lists VPWR and VGND as supply pins", "[cap:digital-flow-block-import][req:Pin mapping]") {
  FakeDigitalService s;
  s.details["spm"] = spm_detail();
  DigitalBlockInspectorModel m(s);
  REQUIRE(m.show(std::string{"spm"}));
  const InspectorView& v = *m.view();
  CHECK(v.supply_pins == std::vector<InspectorPinRow>{{"VPWR", "inout", "power"}, {"VGND", "inout", "ground"}});
  CHECK(v.pins == std::vector<InspectorPinRow>{{"clk", "input", "clock"}, {"x[0]", "input", "signal"},
                                                {"y", "output", "signal"}});
  CHECK_FALSE(m.show(std::string{"nosuch"}));
  CHECK_FALSE(m.view());
  CHECK(m.show(std::nullopt));
}

TEST_CASE("size and hash texts", "[cap:digital-flow-block-import][req:Attached views]") {
  CHECK(size_text(512) == "512 B");
  CHECK(size_text(1024) == "1.0 KiB");
  CHECK(size_text(38912) == "38 KiB");
  CHECK(size_text(std::uint64_t{3} << 30U) == "3.0 GiB");
  CHECK(short_hash("abc") == "abc");
  CHECK(is_attachment("klayout_gds"));
  CHECK_FALSE(is_attachment("pnl"));
}

TEST_CASE("Digital menu holds the R1 block items after the wrapper menus",
          "[cap:digital-flow-block-import][req:Platform availability]") {
  MenuBarView view;
  for (const char* t : {"File", "Options", "Devices 1"}) {
    MenuBarMenu m;
    m.title = t;
    m.pdk = std::string{t} == "Devices 1";
    view.menus.push_back(m);
  }
  view.divider = 2;
  add_digital_menu(view, DigitalMenuInputs{});
  REQUIRE(view.menus.size() == 4);
  CHECK(view.menus[2].title == "Digital");
  CHECK(view.divider == 3);
  std::vector<std::string> labels;
  for (const MenuBarItem& i : view.menus[2].items) labels.push_back(i.label);
  CHECK(labels == std::vector<std::string>{"Blocks", "Import Block…", "Place Block…", "Supply…", "", "Flow Designs…",
                                           "Installations…", "Run…", "Runs…", "Compare Runs…", "Export Macro…", "",
                                           "Show Halo"});
  const MenuBarItem& halo = view.menus[2].items.back();
  CHECK(halo.kind == MenuBarItem::Kind::check);
  CHECK(menu_item_script(halo) == "set ::Hefesto(digital_halo) 1");
  CHECK(is_digital_action(view.menus[2].items[1].script));
  CHECK(std::all_of(view.menus[2].items.begin(), view.menus[2].items.end(),
                    [](const MenuBarItem& i) { return i.enabled; }));
  // A second call replaces the menu instead of adding another one.
  add_digital_menu(view, DigitalMenuInputs{.ipad = false, .halo_shown = true, .has_blocks = true});
  CHECK(view.menus.size() == 4);
  CHECK(view.menus[2].items.back().checked);
}

TEST_CASE("on iPad the Digital menu disables Import Block with DIGITAL-BLOCK-011",
          "[cap:digital-flow-block-import][req:Platform availability]") {
  const MenuBarMenu m = digital_menu(DigitalMenuInputs{.ipad = true, .halo_shown = false, .has_blocks = true});
  const MenuBarItem& import = m.items[1];
  CHECK_FALSE(import.enabled);
  CHECK(import.tooltip == "◆ DIGITAL-BLOCK-011 Importing and updating blocks is available only in the desktop app.");
  CHECK(m.items[2].enabled);  // placing stored blocks works on every platform
}

TEST_CASE("on iPad the Digital menu disables Run and Export Macro in place",
          "[cap:digital-flow-run][req:Platform availability]") {
  const MenuBarMenu m = digital_menu(DigitalMenuInputs{.ipad = true, .halo_shown = false, .has_blocks = true});
  const auto item = [&m](std::string_view script) {
    return *std::find_if(m.items.begin(), m.items.end(), [script](const MenuBarItem& i) { return i.script == script; });
  };
  CHECK_FALSE(item(kFlowRunScript).enabled);
  CHECK(item(kFlowRunScript).tooltip.find("DIGITAL-RUN-001") != std::string::npos);
  CHECK_FALSE(item(kExportMacroScript).enabled);
  CHECK(item(kRunsWindowScript).enabled);  // browsing results works on every platform (Q-DIGITAL-1)
  CHECK(item(kFlowDesignsScript).enabled);
}

TEST_CASE("every Digital window action is a window command name", "[cap:digital-flow-run][req:Flow commands]") {
  const auto actions = digital_window_actions();
  CHECK(actions.size() == 10);
  for (const auto& [script, label] : actions) {
    CHECK(is_digital_action(script));
    CHECK(script.starts_with("hefesto::digital_"));
    CHECK_FALSE(label.empty());
  }
  CHECK_FALSE(is_digital_action("hefesto::new_project"));
}

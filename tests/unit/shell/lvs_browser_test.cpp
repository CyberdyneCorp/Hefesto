// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop's LVS result browser (openspec/changes/m9-lvs-simulation
// tasks 17.1, 17.2; SHELL, M9 R9; board docs/design/mockups/LVS-Browser.dc.html):
// the pair rows in queue order with their status, counts and flattened /
// black-boxed markers, the mismatch groups, the pin table and the property
// errors, the probe command of each object row, the summary and the body
// notices, and the status chip that opens it. The netgen-compat setting
// changes none of it. Every result is Hefesto-authored.
//
// Owner: SHELL (M9 R9).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/lvs/cmd/view_model.hpp"
#include "hefesto/shell/lvs_browser.hpp"
#include "hefesto/shell/lvs_probe.hpp"

using namespace hefesto;
using namespace hefesto::shell;

namespace {

lvs::BrowserPair pair(std::string cell, std::string status) {
  lvs::BrowserPair p;
  p.cell1 = cell;
  p.cell2 = std::move(cell);
  p.status = std::move(status);
  return p;
}

/// `nand2` failed and was flattened into `top`, which then matched
/// ("Navigate to failing cell").
lvs::BrowserModel flattened_nand2() {
  lvs::BrowserModel m;
  m.overall = "mismatch";
  m.failed_subcells = {"nand2"};
  lvs::BrowserPair nand2 = pair("nand2", "mismatch");
  nand2.devices1 = 4;
  nand2.devices2 = 4;
  nand2.nets1 = 6;
  nand2.nets2 = 5;
  nand2.flattened = true;
  lvs::MismatchClass<lvs::NetFragment> nets;
  nets.first.push_back(lvs::NetFragment{"/x1/n3", {}});
  nets.second.push_back(lvs::NetFragment{"n3", {}});
  nets.second.push_back(lvs::NetFragment{"n4", {}});
  nand2.net_fragments.push_back(nets);
  lvs::MismatchClass<lvs::InstanceFragment> devices;
  devices.first.push_back(lvs::InstanceFragment{"M3", {}});
  nand2.device_fragments.push_back(devices);
  nand2.pins = {{"A", "A"}, {"B", ""}};
  lvs::PropertyPair prop;
  prop.device1 = "M1";
  prop.device2 = "M1";
  prop.values1 = {{"W", "1.0"}};
  prop.values2 = {{"W", "2.0"}};
  nand2.properties.push_back(prop);
  m.pairs.push_back(nand2);
  lvs::BrowserPair top = pair("top", "match");
  top.devices1 = 8;
  top.devices2 = 8;
  top.nets1 = 9;
  top.nets2 = 9;
  m.pairs.push_back(top);
  m.comp_out = "Subcircuit summary:\n";
  return m;
}

std::vector<std::string> column(const LvsBrowser& b, int c) {
  std::vector<std::string> out;
  for (std::size_t i = 0; i < b.row_count(); ++i) out.push_back(b.cell_text(i, c));
  return out;
}

}  // namespace

TEST_CASE("Navigate to failing cell", "[cap:lvs-command][req:Result browser]") {
  LvsBrowser browser;
  browser.set_result("top", flattened_nand2());
  // Pairs in queue order; the failing pair opens with its mismatch groups.
  REQUIRE(browser.row_count() >= 2);
  CHECK(browser.cell_text(0, 0) == "nand2 vs nand2");
  CHECK(browser.cell_text(0, 1) == "■ mismatch");
  CHECK(browser.cell_text(0, 2) == "4/4 devices · 6/5 nets · flattened");
  CHECK(browser.expanded(0));
  const std::size_t top = browser.pair_row(1);
  CHECK(browser.cell_text(top, 0) == "top vs top");
  CHECK(browser.cell_text(top, 1) == "● match");  // `top` with its own status
  CHECK(browser.cell_text(top, 2) == "8/8 devices · 9/9 nets");
  CHECK_FALSE(browser.expanded(top));
  CHECK(browser.summary() == "■ mismatch · 1 of 2 pairs mismatched · 1 failed subcell");
  CHECK(browser.model().comp_out == "Subcircuit summary:\n");  // the raw log
}

TEST_CASE("The browser lists mismatch groups, pins and property errors", "[cap:lvs-command][req:Result browser]") {
  LvsBrowser browser;
  browser.set_result("top", flattened_nand2());
  const std::vector<std::string> names = column(browser, 0);
  // Mismatch groups start open; the pin table and property errors closed.
  const std::vector<std::string> expected{"nand2 vs nand2",   "  Nets",         "    Net: /x1/n3", "    Net: n3",
                                          "    Net: n4",      "  Devices",      "    Device: M3",  "  Pins",
                                          "  Property errors", "top vs top"};
  CHECK(names == expected);
  CHECK(browser.cell_text(2, 1) == "circuit 1 · group 1");
  CHECK(browser.cell_text(3, 1) == "circuit 2 · group 1");
  REQUIRE(browser.toggle(7));  // Pins
  CHECK(browser.cell_text(8, 0) == "    A = A");
  CHECK(browser.cell_text(8, 1) == "● paired");
  CHECK(browser.cell_text(9, 0) == "    B = (no pin)");
  CHECK(browser.cell_text(9, 1) == "■ unpaired");
  REQUIRE(browser.toggle(10));  // Property errors
  CHECK(browser.cell_text(11, 0) == "    M1 vs M1");
  CHECK(browser.cell_text(11, 2) == "W=1.0 | W=2.0");
  CHECK(browser.row_accessible_name(7) == "Pins, 2, expanded");
  CHECK_FALSE(browser.toggle(2));  // an object row does not toggle
  REQUIRE(browser.toggle(0));      // the pair collapses
  CHECK(browser.row_count() == 2);
}

TEST_CASE("Browser rows cross-probe through the lvs probe command", "[cap:lvs-command][req:Cross-probing]") {
  LvsBrowser browser;
  browser.set_result("top", flattened_nand2());
  CHECK(browser.command(2) == "lvs probe net 1 /x1/n3 nand2");  // a subcell pair names its cell
  CHECK(browser.command(3) == "lvs probe net 2 n3 nand2");
  CHECK(browser.command(6) == "lvs probe device 1 M3 nand2");
  CHECK_FALSE(browser.command(0));  // a pair row toggles
  CHECK_FALSE(browser.command(1));  // so does a section row
  const auto net = browser.object(2);
  REQUIRE(net);
  CHECK(net->kind == lvs::ObjectRef::Kind::net);
  CHECK(net->pair == 0);
  CHECK(net->circuit == 1);
  CHECK(net->name == "/x1/n3");
  REQUIRE(browser.toggle(7));                       // Pins
  CHECK(browser.command(9) == "lvs probe pin 1 B nand2");
  CHECK(lvs_probe_command(lvs::ObjectRef::Kind::net, 2, "a b") == "lvs probe net 2 {a b}");
  CHECK(kLvsProbeClearCommand == "lvs probe clear");
}

TEST_CASE("A new result keeps the open pairs", "[cap:lvs-command][req:Result browser]") {
  LvsBrowser browser;
  browser.set_result("top", flattened_nand2());
  REQUIRE(browser.toggle(0));                        // close nand2
  REQUIRE(browser.toggle(browser.pair_row(1)));      // open top
  browser.set_result("top", flattened_nand2());
  CHECK_FALSE(browser.expanded(0));
  CHECK(browser.expanded(browser.pair_row(1)));
  browser.clear();
  CHECK_FALSE(browser.has_result());
  CHECK(browser.row_count() == 0);
  CHECK(browser.summary() == "◆ LVS not run");
}

TEST_CASE("Pair status shapes and the browser body", "[cap:lvs-command][req:Result browser]") {
  CHECK(lvs_pair_kind("match") == StatusKind::success);
  CHECK(lvs_pair_kind("black-box") == StatusKind::info);
  CHECK(lvs_pair_kind("match-property-errors") == StatusKind::warning);
  CHECK(lvs_pair_kind("symmetric") == StatusKind::warning);
  CHECK(lvs_pair_kind("mismatch") == StatusKind::error);
  CHECK(lvs_browser_state(false, false, lvs::ChipState::not_run) == LvsBrowserState::not_run);
  CHECK(lvs_browser_state(true, true, lvs::ChipState::match) == LvsBrowserState::running);
  CHECK(lvs_browser_state(true, false, lvs::ChipState::stale) == LvsBrowserState::stale);
  CHECK(lvs_browser_state(true, false, lvs::ChipState::mismatch) == LvsBrowserState::populated);
  CHECK_FALSE(lvs_browser_notice(LvsBrowserState::populated, "inv"));
  const auto stale = lvs_browser_notice(LvsBrowserState::stale, "inv");
  REQUIRE(stale);
  CHECK(stale->kind == StatusKind::warning);
  CHECK(stale->title == "LVS stale");
  lvs::BrowserModel clean;
  clean.overall = "clean";
  clean.pairs.push_back(pair("inv", "match"));
  LvsBrowser browser;
  browser.set_result("inv", clean);
  CHECK(browser.summary() == "● clean · 1 pair");
  CHECK_FALSE(browser.expanded(0));  // nothing failed: nothing opens
}

// M10 digital flow task 13.4: the block sign-off evidence lines follow the
// log in the comp.out tab, after an empty line; with no block, the log alone.
TEST_CASE("The comp.out tab ends with the block sign-off evidence",
          "[cap:digital-flow-mixed-signal][req:LVS with black-boxed blocks]") {
  const std::vector<std::string> evidence{"Block sign-off evidence:", "  blk: design__lvs_error__count 0"};
  CHECK(lvs_log_lines("Circuits match.\nDone.\n", {}) == std::vector<std::string>{"Circuits match.", "Done."});
  CHECK(lvs_log_lines("Circuits match.\n", evidence) ==
        std::vector<std::string>{"Circuits match.", "", "Block sign-off evidence:",
                                 "  blk: design__lvs_error__count 0"});
  CHECK(lvs_log_lines("", evidence) == evidence);
  CHECK(lvs_log_lines("", {}).empty());
}

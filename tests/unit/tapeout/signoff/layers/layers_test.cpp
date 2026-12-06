// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `.lyp` reader, grid and path table, layer item and export-dependent
// findings (openspec/changes/m13-tapeout-signoff tasks.md 8.2-8.4; design
// D9, Q-TAPEOUT-59, -60, -63, -145). Native: one behaviour in both
// magic-compat modes; the caps are tested at and one past each limit.
//
// Owner: LAYERS.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <string>

#include "../round2_fixture.hpp"
#include "hefesto/tapeout/signoff/layers/evaluator.hpp"
#include "hefesto/tapeout/signoff/layers/layers.hpp"
#include "hefesto/tapeout/signoff/structure/evaluators.hpp"

using namespace signoff_test;

namespace {

constexpr std::string_view kLyp = R"(<?xml version="1.0" encoding="utf-8"?>
<layer-properties>
 <properties><name>met1.drawing - 68/20</name><source>68/20@1</source></properties>
 <properties><source>met5.drawing 72/20@1</source></properties>
 <properties><name>wild</name><source>*/*@*</source></properties>
 <properties>
  <name>group</name>
  <group-members><name>li1.pin</name><source>67/16@1</source></group-members>
  <group-members><properties><name>prBoundary.boundary</name><source>235/4@1</source></properties></group-members>
 </properties>
</layer-properties>
)";

std::string lyp_with(std::size_t entries) {
  std::string text = "<layer-properties>";
  for (std::size_t i = 0; i < entries; ++i) {
    text += "<properties><source>" + std::to_string(i) + "/0@1</source></properties>";
  }
  return text + "</layer-properties>";
}

st::StructureTable table_with(std::vector<st::LayerPair> layers, std::vector<st::LayerPair> texts = {}) {
  st::StructureTable table;
  st::StructureInfo top;
  top.name = "top";
  top.definitions = 1;
  top.layers.insert(layers.begin(), layers.end());
  top.text_layers.insert(texts.begin(), texts.end());
  table.structures.push_back(top);
  table.tops = {0};
  return table;
}

}  // namespace

TEST_CASE("read_lyp collects every numeric source, group members included",
          "[cap:tapeout-signoff-checklist][req:Checklist profiles]") {
  auto entries = so::parse_lyp(kLyp);
  REQUIRE(entries.ok());
  REQUIRE(entries.value().size() == 4);
  CHECK(entries.value()[0] == so::LypEntry{"met1.drawing", {68, 20}});
  CHECK(entries.value()[1] == so::LypEntry{"met5.drawing", {72, 20}});
  CHECK(entries.value()[2] == so::LypEntry{"li1.pin", {67, 16}});  // a group member is an entry
  CHECK(entries.value()[3] == so::LypEntry{"prBoundary.boundary", {235, 4}});
  hefesto::gds::MemorySource source{std::vector<std::byte>(reinterpret_cast<const std::byte*>(kLyp.data()),  // NOLINT
                                                           reinterpret_cast<const std::byte*>(kLyp.data()) + kLyp.size())};  // NOLINT
  auto pairs = so::read_lyp(source);
  REQUIRE(pairs.ok());
  CHECK(pairs.value() == std::vector<so::LayerPair>{{67, 16}, {68, 20}, {72, 20}, {235, 4}});
}

TEST_CASE(".lyp entry and size caps are checked at and past the limit",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  CHECK(so::parse_lyp(lyp_with(10'000)).ok());
  auto over = so::parse_lyp(lyp_with(10'001));
  REQUIRE_FALSE(over.ok());
  CHECK(over.error().code == "TAPEOUT-SIGNOFF-212");
  const std::string base = "<layer-properties></layer-properties>";
  std::string at_cap = base + std::string((std::size_t{16} << 20U) - base.size(), ' ');
  CHECK(so::parse_lyp(at_cap).ok());
  at_cap.push_back(' ');
  auto too_big = so::parse_lyp(at_cap);
  REQUIRE_FALSE(too_big.ok());
  CHECK(too_big.error().code == "TAPEOUT-SIGNOFF-211");
  CHECK(so::parse_lyp("<!DOCTYPE x><layer-properties/>").error().code == "TAPEOUT-SIGNOFF-201");
}

TEST_CASE("the grid and .lyp path table follow Q-TAPEOUT-60", "[cap:tapeout-signoff-checklist][req:Checklist profiles]") {
  CHECK(so::grid_for("sky130") == 5);
  CHECK(st::builtin_grid_nm("ihp-sg13g2") == 5.0);  // STRUCT reads the LAYERS table
  CHECK(so::lyp_path_for("sky130", "sky130B") == "libs.tech/klayout/tech/sky130B.lyp");
  CHECK(so::lyp_path_for("gf180mcu", "gf180mcuD") == "libs.tech/klayout/tech/gf180mcu.lyp");
  CHECK(so::lyp_path_for("ihp-sg13g2", "ihp-sg13g2") == "libs.tech/klayout/tech/sg13g2.lyp");
  CHECK_FALSE(so::lyp_path_for("scmos", "").has_value());
}

TEST_CASE("profile layer texts resolve through .lyp names, globs and pairs",
          "[cap:tapeout-signoff-checklist][req:Layer-map sanity]") {
  auto entries = so::parse_lyp(kLyp).value();
  so::LayerRules rules;
  rules.valid = {"81/4"};
  rules.forbidden = {"met5.*", "li1"};
  const auto lists = so::resolve_layer_lists(entries, rules);
  CHECK(lists.valid == std::vector<so::LayerPair>{{67, 16}, {68, 20}, {72, 20}, {81, 4}, {235, 4}});
  CHECK(lists.forbidden == std::vector<so::LayerPair>{{67, 16}, {72, 20}});
}

TEST_CASE("Unknown datatype", "[cap:tapeout-signoff-checklist][req:Layer-map sanity]") {
  auto entries = so::parse_lyp(kLyp).value();
  so::LayerRules rules;
  rules.forbidden = {"met5.*"};
  const auto lists = so::resolve_layer_lists(entries, rules);
  const auto item = so::check_layers(table_with({{68, 20}, {68, 99}, {72, 20}}, {{68, 5}}), lists);
  CHECK(item.result == so::Result::fail);
  REQUIRE(item.messages.size() == 3);
  CHECK(item.messages[0].text == "Layer (68, 5) is not a valid layer of the PDK");  // text types count too
  CHECK(item.messages[1].text == "Layer (68, 99) is not a valid layer of the PDK");
  CHECK(item.messages[1].code == "TAPEOUT-SIGNOFF-220");
  CHECK(item.messages[2].text == "Forbidden layer met5.drawing (72, 20)");
  CHECK(item.messages[2].code == "TAPEOUT-SIGNOFF-221");
  REQUIRE(item.markers.size() == 3);
  CHECK(item.markers[2].rule == "forbidden-layer");
  CHECK(item.markers[2].layer == so::LayerPair{72, 20});
  CHECK(so::check_layers(table_with({{68, 20}}), lists).result == so::Result::pass);
}

TEST_CASE("a layer pair outside int32 is never valid", "[cap:tapeout-signoff-checklist][req:Layer-map sanity]") {
  const auto item = so::check_layers(table_with({{std::uint64_t{1} << 40U, 0}}), so::LayerLists{});
  CHECK(item.result == so::Result::fail);
  CHECK(item.messages.front().text == "Layer (1099511627776, 0) is not a valid layer of the PDK");
}

TEST_CASE("Headless run of a foreign file", "[cap:tapeout-signoff-checklist][req:Export-dependent findings]") {
  const auto findings = so::export_findings(so::ExportContext{});
  REQUIRE(findings.size() == 3);
  CHECK(findings[0].id == "layers:dropped-types");
  CHECK(findings[0].result == so::Result::not_applicable);
  CHECK(findings[0].messages.front().text == "Types dropped on export: not-applicable (file not exported in this session)");
  CHECK(findings[1].id == "cell-names:renamed");
  CHECK(findings[1].result == so::Result::not_applicable);
  CHECK(findings[1].messages.front().text.find("file not exported in this session") != std::string::npos);
  CHECK(findings[2].result == so::Result::not_applicable);
}

TEST_CASE("a same-session export lists renamed cells and dropped types",
          "[cap:tapeout-signoff-checklist][req:Export-dependent findings]") {
  const so::ExportRecord record{"abc", {"top/inv -> top_inv"}};
  so::ExportContext context;
  context.export_record = &record;
  auto findings = so::export_findings(context);
  CHECK(findings[0].messages.front().text.find("no layout loaded") != std::string::npos);
  CHECK(findings[1].result == so::Result::warning);
  CHECK(findings[1].messages.back().text == "Cells renamed on export: top/inv -> top_inv");
  context.top_cell_loaded = true;
  context.dropped_types = {"mimcap"};
  findings = so::export_findings(context);
  CHECK(findings[0].result == so::Result::warning);
  CHECK(findings[0].messages.back().text == "Types dropped on export: mimcap");
  context.dropped_types.clear();
  CHECK(so::export_findings(context)[0].result == so::Result::pass);
}

TEST_CASE("a warning finding turns a passing item into a warning (Q-TAPEOUT-145)",
          "[cap:tapeout-signoff-checklist][req:Export-dependent findings]") {
  so::ItemOutcome outcome;
  outcome.result = so::Result::pass;
  so::ItemResult finding;
  finding.result = so::Result::warning;
  finding.messages.push_back(so::Message{"TAPEOUT-SIGNOFF-223", "Cells renamed on export: a", std::nullopt});
  so::append_finding(outcome, finding);
  CHECK(outcome.result == so::Result::warning);
  outcome.result = so::Result::fail;
  so::append_finding(outcome, finding);
  CHECK(outcome.result == so::Result::fail);
  CHECK(outcome.messages.size() == 2);
}

TEST_CASE("the layer item is not-run naming the .lyp path when the PDK has none",
          "[cap:tapeout-signoff-checklist][req:Checklist profiles]") {
  for (const bool compat : {true, false}) {
    DefaultRun f{profile_with("sky130", {"layers"})};
    f.context.magic_compat = compat;
    const auto run = f.run();
    const auto& item = DefaultRun::item(run, "layers");
    CHECK(item.result == so::Result::not_run);
    CHECK(item.messages.front().code == "TAPEOUT-SIGNOFF-210");
    CHECK(has_message(item, "/pdk/sky130A/libs.tech/klayout/tech/sky130A.lyp"));
  }
}

TEST_CASE("the layer item reads the PDK .lyp and the cell-names item the export record",
          "[cap:tapeout-signoff-checklist][req:Export-dependent findings]") {
  DefaultRun f{profile_with("sky130", {"layers"}), one_rect_gds("top", 68, 99)};
  REQUIRE(f.files.create_directories("/pdk/sky130A/libs.tech/klayout/tech").ok());
  REQUIRE(f.files.write_atomic("/pdk/sky130A/libs.tech/klayout/tech/sky130A.lyp", std::string{kLyp}).ok());
  const auto run = f.run();
  const auto& layers = DefaultRun::item(run, "layers");
  CHECK(layers.result == so::Result::fail);
  CHECK(has_message(layers, "(68, 99)"));
  CHECK(has_message(layers, "file not exported in this session"));
  CHECK(layers.fingerprint.get("file:lyp").has_value());
  const auto& names = DefaultRun::item(run, "cell-names");
  CHECK(has_message(names, "Cells renamed on export: not-applicable (file not exported in this session)"));
}

TEST_CASE("the pinned PDK .lyp files parse (skipped without .cache/pdks)",
          "[cap:tapeout-signoff-checklist][req:Checklist profiles]") {
  const std::filesystem::path root = std::filesystem::path{HEFESTO_SOURCE_DIR} / ".cache/pdks/ciel";
  int parsed = 0;
  if (std::filesystem::exists(root)) {
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
      if (entry.path().extension() == ".lyp") {
        hefesto::platform::LocalFileSystem files;
        auto source = hefesto::gds::open_source(files, entry.path());
        REQUIRE(source.ok());
        auto lyp = so::read_lyp_entries(*source.value());
        INFO(entry.path().string());
        CHECK(lyp.ok());
        ++parsed;
      }
    }
  }
  if (parsed == 0) {
    SKIP("no .lyp in .cache/pdks (the pinned PDKs' klayout trees are fetched in CI)");
  }
}

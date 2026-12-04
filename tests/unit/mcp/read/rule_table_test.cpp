// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The compiled rule table of Q-AGENT-2 (`tech_rules`, `hefesto://tech/rules`)
// against the loaded DRC style: a small technology with known rules and, when
// the pinned PDK is in .cache/pdks, sky130A's metal1 width and spacing.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server tasks.md 5.2).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "hefesto/diag/sink.hpp"
#include "hefesto/drc/rules/style.hpp"
#include "hefesto/editor/coordinate_units.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/tools/read/rule_table.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/tech/technology.hpp"
#include "reference_data.hpp"

namespace {

namespace mcp = hefesto::mcp;
using hefesto::editor::EditorState;

const mcp::read::RuleRow* find_row(const mcp::read::RuleTable& table, std::string_view kind, std::string_view layer) {
  const auto it = std::ranges::find_if(table.rows, [&](const auto& r) { return r.kind == kind && r.layer == layer; });
  return it == table.rows.end() ? nullptr : &*it;
}

bool load(EditorState& editor, const std::string& path) {
  hefesto::platform::LocalFileSystem files;
  hefesto::diag::CollectingSink sink;
  auto loaded = hefesto::tech::load_technology(files, path, hefesto::tech::LoadOptions{}, sink);
  if (!loaded.ok()) {
    return false;
  }
  editor.technology = loaded.value();
  return hefesto::drc::reload_rules(editor, sink);
}

}  // namespace

TEST_CASE("exact_microns gives exact decimals from the output scale",
          "[cap:agent-mcp-server][req:Argument units and coordinates]") {
  hefesto::cmd::CoordinateUnits units;
  CHECK_FALSE(mcp::read::exact_microns(10, units).has_value());
  units.cif_scale = std::array<std::int64_t, 2>{1, 1};  // 10 nm per internal unit
  CHECK(mcp::read::exact_microns(14, units) == "0.14");
  CHECK(mcp::read::exact_microns(200, units) == "2");
  CHECK(mcp::read::exact_microns(-5, units) == "-0.05");
  CHECK(mcp::read::exact_microns(0, units) == "0");
  CHECK(mcp::read::exact_microns(83, units, true) == "0.0083");
  units.cif_scale = std::array<std::int64_t, 2>{1, 2};  // 5 nm
  CHECK(mcp::read::exact_microns(23, units) == "0.115");
  units.cif_scale = std::array<std::int64_t, 2>{1, 3};  // 10/3 nm: no finite decimal for 1
  CHECK_FALSE(mcp::read::exact_microns(1, units).has_value());
  CHECK(mcp::read::exact_microns(3, units) == "0.01");
}

TEST_CASE("tech_rules: sky130A metal1 width and spacing from the DRC style",
          "[cap:agent-mcp-server][req:Tool catalogue][cap:agent-architecture][req:Grounding context]") {
  const auto file = hefesto::test::pinned_sky130a_tech();
  if (!file) {
    SKIP("sky130A tech file not in .cache/pdks");
  }
  EditorState editor;
  REQUIRE(load(editor, file->string()));
  REQUIRE(editor.drc.rules != nullptr);
  const auto units = hefesto::editor::coordinate_units(editor);
  const auto table = mcp::read::compile_rule_table(*editor.drc.rules, *editor.technology);
  const auto* width = find_row(table, "width", "metal1");
  REQUIRE(width != nullptr);
  CHECK(mcp::read::exact_microns(width->value_iu, units) == "0.14");
  CHECK(width->why.find("met1.1") != std::string::npos);
  const auto* spacing = find_row(table, "spacing", "metal1");
  REQUIRE(spacing != nullptr);
  CHECK(mcp::read::exact_microns(spacing->value_iu, units) == "0.14");
  CHECK(spacing->why.find("met1.2") != std::string::npos);
  const std::string tsv = mcp::read::rule_table_tsv(table, units);
  CHECK(tsv.starts_with("kind\tlayer\tother\tvalue_um\twhy\n"));
  CHECK(tsv.find("width\tmetal1\t\t0.14\t") != std::string::npos);
}

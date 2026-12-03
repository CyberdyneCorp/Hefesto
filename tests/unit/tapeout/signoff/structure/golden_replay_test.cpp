// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Replay of the structural parts of the golden cases TAPEOUT-SIGNOFF-01..07,
// -17, -20 and -21 (tasks.md 4.7; design D12). Each case's cmd.json lists
// runs (input, profile id, profile_overrides); oracle.json lists, per run,
// the expected result, message fragments and offenders of some items. This
// test runs the structural items on each run's input and compares the
// structural items of the oracle: the result, each message fragment
// (contained in one of the item's messages), and the offenders (a `point`
// with cell and layer must be a marker; a `name` must appear in a message;
// any other offender is counted against the item's markers). Items of other
// workstreams (layers, magic-drc, density, renamed-names, ...) and the
// `rest` of a stopped run (orchestration) are left to their owners.
//
// The cases are authored and captured by the GOLDEN workstream in parallel;
// a case not on this branch SKIPs with a message, and the final replay runs
// at round integration. The program profiles tinytapeout-sky130A and
// waferspace-gf180mcu belong to m13-tapeout-shuttle; until they are on main
// this test uses their structural fields (top rule, slots, boundary layer,
// origin and unit requirements, seal ring) as defined in the cases' hand
// oracles.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "hefesto/tapeout/signoff/structure/evaluators.hpp"
#include "structure_fixture.hpp"

using namespace signoff_test;
namespace so = hefesto::tapeout::signoff;
using nlohmann::json;

namespace {

const std::filesystem::path kGolden = std::filesystem::path(HEFESTO_SOURCE_DIR) / "tests/golden/TAPEOUT";

json read_json(const std::filesystem::path& path) {
  std::ifstream in(path);
  return json::parse(in);
}

Bytes read_bytes(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  Bytes out(text.size());
  std::transform(text.begin(), text.end(), out.begin(), [](char c) { return static_cast<std::byte>(c); });
  return out;
}

/// The structural fields of the shuttle change's program profiles.
std::optional<so::ChecklistProfile> program_profile(const std::string& id) {
  so::ChecklistProfile p;
  p.id = id;
  p.version = 1;
  if (id == "tinytapeout-sky130A") {
    p.pdk.family = "sky130";
    p.top.pattern = "tt_um_*";
    p.top.equals_file_stem = true;
    p.slots.push_back(so::Slot{"1x1", 161.0, 111.52, ""});
    p.layers.boundary = "prBoundary.boundary";
    p.requirements.origin_zero = true;
    p.requirements.dbu_0_001 = true;
    return p;
  }
  if (id == "waferspace-gf180mcu") {
    p.pdk.family = "gf180mcu";
    for (const char* slot : {"1x1", "0p5x1", "1x0p5", "0p5x0p5"}) {
      p.slots.push_back(so::Slot{slot, 0, 0, "waferspace"});
    }
    p.requirements.seal_ring = true;
    p.requirements.origin_zero = true;
    p.requirements.dbu_0_001 = true;
    return p;
  }
  return std::nullopt;
}

std::optional<so::ChecklistProfile> profile_of(const std::string& id) {
  if (id.starts_with("generic-")) {
    return so::generic_profile(id.substr(8));
  }
  return program_profile(id);
}

bool is_structural(const std::string& id) {
  return std::find(std::begin(st::kStructureItems), std::end(st::kStructureItems), id) != std::end(st::kStructureItems);
}

bool any_message_contains(const so::ItemResult& r, const std::string& fragment) {
  return std::any_of(r.messages.begin(), r.messages.end(),
                     [&](const so::Message& m) { return m.text.find(fragment) != std::string::npos; });
}

void compare_offenders(const so::ItemResult& r, const json& offenders) {
  std::size_t counted = 0;
  for (const json& o : offenders) {
    if (o.contains("name")) {
      CHECK(any_message_contains(r, o["name"].get<std::string>()));
      continue;
    }
    ++counted;
    if (o.contains("point")) {
      const so::Point at{o["point"][0].get<std::int64_t>(), o["point"][1].get<std::int64_t>()};
      const bool found = std::any_of(r.markers.begin(), r.markers.end(), [&](const so::Marker& m) {
        return m.cell == o["cell"].get<std::string>() && m.geometry.points == std::vector<so::Point>{at};
      });
      CHECK(found);
    }
  }
  if (counted > 0) {
    CHECK(r.markers.size() == counted);
  }
}

void compare_item(const so::ItemResult& r, const json& expected) {
  INFO("item " << r.id);
  CHECK(std::string(so::to_string(r.result)) == expected["result"].get<std::string>());
  for (const json& fragment : expected.value("messages", json::array())) {
    CHECK(any_message_contains(r, fragment.get<std::string>()));
  }
  if (expected.contains("offenders")) {
    compare_offenders(r, expected["offenders"]);
  }
}

st::StructureInputs inputs_of(const json& run) {
  st::StructureInputs inputs;
  inputs.file_stem = st::file_stem(run["input"].get<std::string>());
  inputs.pdk_libraries = {"sky130_fd_pr", "sky130_fd_sc_hd", "gf180mcu_fd_sc_mcu7t5v0", "sg13g2_stdcell"};
  const json overrides = run.value("profile_overrides", json::object());
  if (overrides.contains("slot")) {
    inputs.slot = overrides["slot"].get<std::string>();
  } else if (overrides.contains("tiles")) {
    inputs.slot = overrides["tiles"].get<std::string>();
  }
  return inputs;
}

std::vector<so::ItemResult> structural_items(const std::filesystem::path& dir, const json& run) {
  auto profile = profile_of(run["profile"].get<std::string>());
  REQUIRE(profile);
  const json overrides = run.value("profile_overrides", json::object());
  if (overrides.value("prefix_rule", false)) {
    profile->cell_names = so::CellNameRules{std::nullopt, std::string("top")};
  }
  const st::StructureInputs inputs = inputs_of(run);
  auto table = table_of(read_bytes(dir / run["input"].get<std::string>()), st::table_options_for(*profile, inputs));
  REQUIRE(table.ok());
  std::vector<so::ItemResult> items;
  for (const std::string_view id : st::kStructureItems) {
    items.push_back(st::evaluate_structure_item(id, table.value(), *profile, inputs));
  }
  return items;
}

void replay_case(const std::string& id) {
  const std::filesystem::path dir = kGolden / id;
  if (!std::filesystem::exists(dir / "cmd.json") || !std::filesystem::exists(dir / "oracle.json")) {
    SKIP(id << " is not on this branch (GOLDEN authors it in parallel); replayed at round integration");
  }
  const json cmd = read_json(dir / "cmd.json");
  const json oracle = read_json(dir / "oracle.json");
  std::map<std::string, std::vector<so::ItemResult>> by_run;
  for (const json& run : cmd["runs"]) {
    if (!profile_of(run["profile"].get<std::string>())) {
      continue;  // e.g. no-such-profile: a CMD case
    }
    by_run[run["name"].get<std::string>()] = structural_items(dir, run);
  }
  for (const json& expected : oracle["runs"]) {
    const std::string name = expected["name"].get<std::string>();
    INFO(id << " run " << name);
    REQUIRE(by_run.contains(name));
    if (expected.contains("same_items_as")) {
      CHECK(by_run[name] == by_run[expected["same_items_as"].get<std::string>()]);
    }
    for (const json& item : expected.value("items", json::array())) {
      const std::string item_id = item["id"].get<std::string>();
      if (!is_structural(item_id)) {
        continue;
      }
      const auto& results = by_run[name];
      const auto found = std::find_if(results.begin(), results.end(), [&](const so::ItemResult& r) { return r.id == item_id; });
      compare_item(*found, item);
    }
  }
}

}  // namespace

TEST_CASE("golden replay of the structural items: TAPEOUT-SIGNOFF-01..07, -17, -20, -21",
          "[cap:tapeout-signoff-checklist][req:Top-cell rules][req:Cell-name legality and uniqueness]"
          "[req:Boundary and size][req:Zero-area and off-grid geometry][req:Sign-off input identity and freshness]") {
  const auto id = GENERATE(as<std::string>{}, "TAPEOUT-SIGNOFF-01", "TAPEOUT-SIGNOFF-02", "TAPEOUT-SIGNOFF-03",
                           "TAPEOUT-SIGNOFF-04", "TAPEOUT-SIGNOFF-05", "TAPEOUT-SIGNOFF-06", "TAPEOUT-SIGNOFF-07",
                           "TAPEOUT-SIGNOFF-17", "TAPEOUT-SIGNOFF-20", "TAPEOUT-SIGNOFF-21");
  SECTION(id) {
    replay_case(id);
  }
}

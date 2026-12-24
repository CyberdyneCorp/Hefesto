// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waiver store and its evaluation (openspec/changes/m13-tapeout-signoff
// tasks.md 12.1, 12.2; design D11, Q-TAPEOUT-56, -63). Native: the caps
// are tested at and one past each limit.
//
// Owner: WAIVE.

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>
#include <sstream>
#include <string>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/tapeout/signoff/waivers/waivers.hpp"

namespace so = hefesto::tapeout::signoff;

namespace {

so::Geometry box(std::int64_t x1, std::int64_t y1, std::int64_t x2, std::int64_t y2) {
  so::Geometry g;
  g.kind = so::GeometryKind::box;
  g.points = {{x1, y1}, {x2, y2}};
  return g;
}

so::Waiver marker_waiver(so::Geometry g, std::string created = "2026-12-06T10:00:00Z") {
  so::Waiver w;
  w.item = "magic-drc";
  w.rule = "met1.1";
  w.geometry = std::move(g);
  w.reason = "accepted by the foundry";
  w.author = "me";
  w.created = std::move(created);
  return w;
}

so::RunResult run_with_marker(so::Geometry g) {
  so::RunResult run;
  run.state = so::RunState::complete;
  so::ItemResult item;
  item.id = "magic-drc";
  item.result = so::Result::fail;
  item.markers.push_back(so::Marker{"met1.1", "top", std::nullopt, std::move(g)});
  item.messages.push_back(so::Message{"TAPEOUT-SIGNOFF-253", "[INFO]: COUNT: 1", std::nullopt});
  run.items.push_back(item);
  so::ItemResult boundary;
  boundary.id = "boundary";
  boundary.result = so::Result::fail;
  boundary.messages.push_back(so::Message{"TAPEOUT-SIGNOFF-115", "Shapes outside project area", std::nullopt});
  run.items.push_back(boundary);
  return run;
}

so::ChecklistProfile tt_profile() {
  so::ChecklistProfile p;
  p.id = "tinytapeout-sky130A";
  so::ItemSpec boundary;
  boundary.id = "boundary";
  boundary.waivable = false;
  so::ItemSpec drc;
  drc.id = "magic-drc";
  p.checks = {boundary, drc};
  return p;
}

}  // namespace

TEST_CASE("the waiver store round-trips, sorted, with stable ids", "[cap:tapeout-signoff-checklist][req:Waiver store]") {
  so::WaiverStore store;
  REQUIRE(store.add(marker_waiver(box(10, 0, 20, 5))).ok());
  REQUIRE(store.add(marker_waiver(box(0, 0, 5, 5))).ok());
  so::Waiver item_level;
  item_level.item = "boundary";
  item_level.messages_sha256 = "abc";
  item_level.reason = "x";
  REQUIRE(store.add(item_level).ok());
  REQUIRE(store.waivers().size() == 3);
  CHECK(store.waivers()[0].item == "boundary");  // sorted by item, rule, geometry
  CHECK(store.waivers()[1].geometry == box(0, 0, 5, 5));
  CHECK(store.waivers()[1].id.size() == 16);
  CHECK(store.waivers()[1].id == so::waiver_id(store.waivers()[1]));
  hefesto::platform::MemoryFileSystem files;
  REQUIRE(store.save(files, "/p/signoff/waivers.json").ok());
  auto text = files.read("/p/signoff/waivers.json");
  REQUIRE(text.ok());
  auto loaded = so::WaiverStore::parse(text.value());
  REQUIRE(loaded.ok());
  CHECK(loaded.value().waivers() == store.waivers());
  CHECK(loaded.value().to_json() == text.value());
  REQUIRE(loaded.value().remove(store.waivers()[0].id).ok());
  CHECK(loaded.value().waivers().size() == 2);
  CHECK(loaded.value().remove("nope").error().code == "TAPEOUT-SIGNOFF-506");
  CHECK(store.add(marker_waiver(box(0, 0, 5, 5))).error().code == "TAPEOUT-SIGNOFF-506");  // same id
}

TEST_CASE("waiver caps are checked at and past each limit", "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  so::WaiverStore store;
  auto w = marker_waiver(box(0, 0, 1, 1));
  w.reason = std::string(4096, 'r');
  CHECK(store.add(w).ok());
  w.reason = std::string(4097, 'r');
  w.created = "other";
  CHECK(store.add(w).error().code == "TAPEOUT-SIGNOFF-503");
  w.reason.clear();
  CHECK(store.add(w).error().code == "TAPEOUT-SIGNOFF-503");
  so::WaiverLimits limits;
  CHECK(limits.max_entries == 100'000);
  CHECK(limits.max_bytes == std::size_t{16} << 20U);
  const std::string two = R"({"schema":1,"waivers":[{"item":"a","reason":"r","created":"1"},{"item":"a","reason":"r","created":"2"}]})";
  limits.max_entries = 2;
  CHECK(so::WaiverStore::parse(two, limits).ok());
  limits.max_entries = 1;
  CHECK(so::WaiverStore::parse(two, limits).error().code == "TAPEOUT-SIGNOFF-502");
  limits = {};
  limits.max_bytes = two.size();
  CHECK(so::WaiverStore::parse(two, limits).ok());
  limits.max_bytes = two.size() - 1;
  CHECK(so::WaiverStore::parse(two, limits).error().code == "TAPEOUT-SIGNOFF-501");
  CHECK(so::WaiverStore::parse("{\"schema\":2,\"waivers\":[]}").error().code == "TAPEOUT-SIGNOFF-504");
  CHECK(so::WaiverStore::parse(R"({"schema":1,"waivers":[{"reason":"r"}]})").error().code == "TAPEOUT-SIGNOFF-504");
  CHECK(so::WaiverStore::parse(R"({"schema":1,"waivers":[{"item":"a","reason":"r","marker":{"kind":"circle","points":[]}}]})")
            .error()
            .code == "TAPEOUT-SIGNOFF-504");
}

TEST_CASE("a waiver store whose schema is not the integer 1 is refused, not converted",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  // Fuzz regression (fuzz_signoff_waivers): an array schema threw a JSON
  // type_error out of WaiverStore::parse.
  for (const char* schema : {R"([{"id":"x"}])", "1e96", "-1", "1.0", "true", R"("1")"}) {
    INFO(schema);
    const std::string doc = std::string{R"({"schema":)"} + schema + R"(,"waivers":[]})";
    auto store = so::WaiverStore::parse(doc);
    REQUIRE_FALSE(store.ok());
    CHECK(store.error().code == "TAPEOUT-SIGNOFF-504");
  }
  CHECK(so::WaiverStore::parse(R"({"schema":1,"waivers":[]})").ok());
}

TEST_CASE("Marker moved by one grid unit", "[cap:tapeout-signoff-checklist][req:Waiver store]") {
  so::WaiverStore store;
  REQUIRE(store.add(marker_waiver(box(0, 0, 100, 140))).ok());
  const auto profile = tt_profile();
  auto evaluation = so::evaluate(store, run_with_marker(box(0, 0, 100, 140)), profile);
  REQUIRE(evaluation.ok());
  CHECK(evaluation.value().covers("magic-drc"));
  CHECK(evaluation.value().active.size() == 1);
  evaluation = so::evaluate(store, run_with_marker(box(5, 0, 105, 140)), profile);  // moved by 5 nm
  REQUIRE(evaluation.ok());
  CHECK_FALSE(evaluation.value().covers("magic-drc"));
  CHECK(evaluation.value().lapsed == std::vector<std::string>{store.waivers().front().id});
  so::RunResult run = run_with_marker(box(5, 0, 105, 140));
  CHECK(std::find(so::evaluate_ready(run, profile, evaluation.value()).blocking.begin(),
                  so::evaluate_ready(run, profile, evaluation.value()).blocking.end(),
                  "magic-drc") != so::evaluate_ready(run, profile, evaluation.value()).blocking.end());
}

TEST_CASE("an item-level waiver lapses when the item's messages change", "[cap:tapeout-signoff-checklist][req:Waiver store]") {
  so::RunResult run = run_with_marker(box(0, 0, 1, 1));
  so::Waiver w;
  w.item = "magic-drc";
  w.messages_sha256 = so::messages_sha256(run.items.front().messages);
  w.reason = "known";
  so::WaiverStore store;
  REQUIRE(store.add(w).ok());
  auto profile = tt_profile();
  CHECK(so::evaluate(store, run, profile).value().covers("magic-drc"));
  run.items.front().messages.push_back(so::Message{"X", "another", std::nullopt});
  CHECK_FALSE(so::evaluate(store, run, profile).value().covers("magic-drc"));
}

TEST_CASE("Unwaivable precheck item", "[cap:tapeout-signoff-checklist][req:Waivers]") {
  const auto profile = tt_profile();
  const so::RunResult run = run_with_marker(box(0, 0, 1, 1));
  const auto refused = so::refuse_waiver(profile, run, "boundary");
  REQUIRE(refused.has_value());
  CHECK(refused->code == "TAPEOUT-SIGNOFF-505");
  CHECK(refused->text == "boundary cannot be waived: the program's precheck enforces it");
  CHECK_FALSE(so::refuse_waiver(profile, run, "magic-drc").has_value());
  // A waiver already stored for an unwaivable item is inert.
  so::Waiver w;
  w.item = "boundary";
  w.messages_sha256 = so::messages_sha256(run.items[1].messages);
  w.reason = "r";
  so::WaiverStore store;
  REQUIRE(store.add(w).ok());
  const auto evaluation = so::evaluate(store, run, profile).value();
  CHECK_FALSE(evaluation.covers("boundary"));
  CHECK(evaluation.refused.size() == 1);
}

// Round 3 (tasks.md 12.2): every report lists lapsed waivers as well as
// covered ones (spec "Waiver store": lapsed waivers "SHALL be shown as
// lapsed in every report"). Before round 3 the reports carried only the
// `waived` flag of covered items, so a lapsed waiver was invisible.
TEST_CASE("reports list lapsed waivers as well as covered ones", "[cap:tapeout-signoff-checklist][req:Waiver store]") {
  so::WaiverStore store;
  REQUIRE(store.add(marker_waiver(box(0, 0, 100, 140))).ok());
  const std::string id = store.waivers().front().id;
  const auto profile = tt_profile();
  so::RunResult run = run_with_marker(box(5, 0, 105, 140));  // moved: the waiver lapses
  run.run_id = "20261217-100000-lapsed";
  auto evaluation = so::evaluate(store, run, profile);
  REQUIRE(evaluation.ok());
  REQUIRE(evaluation.value().items.size() == 1);
  CHECK(evaluation.value().items.front().lapsed == std::vector<std::string>{id});

  std::ostringstream json;
  so::write_results_json(run, profile, evaluation.value(), json);
  const auto doc = nlohmann::json::parse(json.str());
  const auto& drc = doc["items"][0];
  CHECK(drc["id"] == "magic-drc");
  CHECK_FALSE(drc["waived"].get<bool>());
  REQUIRE(drc["waivers"].size() == 1);
  CHECK(drc["waivers"][0]["id"] == id);
  CHECK(drc["waivers"][0]["state"] == "lapsed");
  CHECK(doc["items"][1]["waivers"].empty());

  std::ostringstream md;
  so::write_results_md(run, profile, evaluation.value(), md);
  CHECK(md.str().find("| `" + id + "` | lapsed |") != std::string::npos);

  std::ostringstream xml;
  so::write_results_xml(run, profile, evaluation.value(), xml);
  CHECK(xml.str().find("<property name=\"lapsed_waivers\" value=\"" + id + "\"/>") != std::string::npos);
  CHECK(xml.str().find("<error type=\"blocking\"") != std::string::npos);  // still a failure

  // The same waiver on the unmoved marker is listed as active and covers the item.
  const so::RunResult same = run_with_marker(box(0, 0, 100, 140));
  evaluation = so::evaluate(store, same, profile);
  REQUIRE(evaluation.ok());
  std::ostringstream covered;
  so::write_results_json(same, profile, evaluation.value(), covered);
  const auto again = nlohmann::json::parse(covered.str());
  CHECK(again["items"][0]["waived"].get<bool>());
  CHECK(again["items"][0]["waivers"][0]["state"] == "active");
  std::ostringstream covered_md;
  so::write_results_md(same, profile, evaluation.value(), covered_md);
  CHECK(covered_md.str().find("| `" + id + "` | active |") != std::string::npos);
}

// Q-TAPEOUT-321: an item whose failures are all covered by waivers reads
// `waived` in results.json and results.md (spec "Checklist model" lists
// `waived` as a result); the evaluated result stays in `evaluated_result`,
// which the reader takes back, so `signoff unwaive` on a stored run
// restores the failure. Before round 3 the reports said `fail` with a
// `waived` flag.
TEST_CASE("an item covered by waivers reads waived in the reports and reads back as evaluated",
          "[cap:tapeout-signoff-checklist][req:Waivers]") {
  so::WaiverStore store;
  REQUIRE(store.add(marker_waiver(box(0, 0, 100, 140))).ok());
  const auto profile = tt_profile();
  so::RunResult run = run_with_marker(box(0, 0, 100, 140));
  run.run_id = "20261217-100000-covered";
  run.key.profile.id = profile.id;
  const auto evaluation = so::evaluate(store, run, profile);
  REQUIRE(evaluation.ok());
  CHECK(so::reported_result(run.items[0], evaluation.value()) == so::Result::waived);
  CHECK(so::reported_result(run.items[1], evaluation.value()) == so::Result::fail);  // boundary: no waiver
  std::ostringstream json;
  so::write_results_json(run, profile, evaluation.value(), json);
  const auto doc = nlohmann::json::parse(json.str());
  CHECK(doc["items"][0]["result"] == "waived");
  CHECK(doc["items"][0]["evaluated_result"] == "fail");
  CHECK(doc["items"][1]["result"] == "fail");
  std::ostringstream md;
  so::write_results_md(run, profile, evaluation.value(), md);
  CHECK(md.str().find("| waived |") != std::string::npos);
  auto back = so::read_results_json(json.str());
  REQUIRE(back.ok());
  CHECK(back.value().run.items[0].result == so::Result::fail);
  // Without a covering waiver the same run reads `fail`.
  std::ostringstream plain;
  so::write_results_json(run, profile, so::WaiverEvaluation{}, plain);
  CHECK(nlohmann::json::parse(plain.str())["items"][0]["result"] == "fail");
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The core adapters of FlowConfigService and FlowResultsService
// (openspec/changes/m10-digital-flow tasks 10.2, 13.2) on the committed
// LibreLane 3.0.17 spm configuration and run fixtures, through the view
// models that use them.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "digital_fixture.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/shell/digital_flow_core_service.hpp"

namespace fs = std::filesystem;
namespace dt = hefesto::digital::test;
using namespace hefesto::shell::digital;

namespace {

const std::string kSpmYaml = "config/librelane-3.0.17/spm.config.yaml";

/// A scratch folder `designs/` holding the spm design (config.yaml) and the
/// captured run `runs/fixture`.
fs::path make_designs(const dt::Scratch& scratch) {
  const fs::path spm = scratch.dir / "designs" / "spm";
  fs::create_directories(spm / "runs");
  fs::copy_file(dt::data(kSpmYaml), spm / "config.yaml");
  fs::copy(dt::data("results/spm_run/runs/fixture"), spm / "runs" / "fixture", fs::copy_options::recursive);
  return spm;
}

const ConfigEntry* entry(const ConfigSnapshot& snap, const std::string& key) {
  const auto it = std::find_if(snap.entries.begin(), snap.entries.end(),
                               [&](const ConfigEntry& e) { return e.key == key; });
  return it == snap.entries.end() ? nullptr : &*it;
}

}  // namespace

TEST_CASE("Core configuration service: designs, editing one key, wrong type",
          "[cap:digital-flow-run][req:Configuration editor]") {
  dt::Scratch scratch;
  const fs::path spm = make_designs(scratch);
  hefesto::platform::LocalFileSystem files;
  CoreFlowConfigService service{files, scratch.dir / "designs"};

  const auto designs = service.list_designs();
  REQUIRE(designs.size() == 1);
  CHECK(designs[0].name == "spm");
  CHECK(designs[0].config_files == std::vector<std::string>{"config.yaml"});
  CHECK(designs[0].last_run_tag == "fixture");

  std::vector<Finding> findings;
  const auto snap = service.open_config(spm.string(), "config.yaml", findings);
  REQUIRE(snap.has_value());
  CHECK(findings.empty());
  CHECK(snap->format == ConfigFormat::yaml);
  CHECK_FALSE(snap->read_only.has_value());
  CHECK(snap->tested_version);
  CHECK(snap->librelane_version == "3.0.17");
  REQUIRE(entry(*snap, "CLOCK_PORT") != nullptr);
  CHECK(entry(*snap, "CLOCK_PORT")->value_text == "clk");

  // Wrong type: refused, the document is unchanged.
  const ServiceResult wrong = service.set_value("CLOCK_PERIOD", "fast");
  CHECK_FALSE(wrong.ok);
  REQUIRE_FALSE(wrong.findings.empty());
  CHECK(wrong.findings[0].code == "DIGITAL-CONFIG-003");

  // Editing one key keeps every other byte.
  const std::string before = dt::read_file(spm / "config.yaml");
  REQUIRE(service.set_value("CLOCK_PERIOD", "12").ok);
  REQUIRE(service.save().ok);
  std::string expected = before;
  const auto at = expected.find("CLOCK_PERIOD: 10\n");
  REQUIRE(at != std::string::npos);
  expected.replace(at, std::string{"CLOCK_PERIOD: 10\n"}.size(), "CLOCK_PERIOD: 12\n");
  CHECK(dt::read_file(spm / "config.yaml") == expected);
}

TEST_CASE("Core configuration service: catalogue types and an untested version",
          "[cap:digital-flow-run][req:Configuration editor]") {
  dt::Scratch scratch;
  hefesto::platform::LocalFileSystem files;
  CoreFlowConfigService service{files, scratch.dir};
  const auto entries = service.catalogue("3.0.17");
  REQUIRE_FALSE(entries.empty());
  const auto period = std::find_if(entries.begin(), entries.end(),
                                   [](const CatalogueEntry& e) { return e.key == "CLOCK_PERIOD"; });
  REQUIRE(period != entries.end());
  CHECK(period->type == KeyType::number);
  CHECK(service.catalogue("9.9.9").empty());
  CHECK(key_type_of("'high'｜'low'") == KeyType::choice);
  CHECK(key_type_of("List[Path]?") == KeyType::list);
  CHECK(key_type_of("Dict[str, str]") == KeyType::dictionary);
}

TEST_CASE("Core configuration service: new flow design and a folder that has one",
          "[cap:digital-flow-run][req:Design directory and configuration file]") {
  dt::Scratch scratch;
  hefesto::platform::LocalFileSystem files;
  CoreFlowConfigService service{files, scratch.dir};
  const NewDesignRequest request{scratch.dir.string(), "counter", "src/counter.v", "clk", "10", ConfigFormat::json};
  REQUIRE(service.new_design(request).ok);
  const std::string text = dt::read_file(scratch.dir / "counter" / "config.json");
  CHECK(text.find("\"DESIGN_NAME\": \"counter\"") != std::string::npos);
  CHECK(text.find("dir::src/counter.v") != std::string::npos);
  // Q-DIGITAL-58: a folder that already holds a configuration is refused and left as it is.
  const ServiceResult again = service.new_design(request);
  CHECK_FALSE(again.ok);
  REQUIRE_FALSE(again.findings.empty());
  CHECK(again.findings[0].code == "DIGITAL-CONFIG-058");
  CHECK(dt::read_file(scratch.dir / "counter" / "config.json") == text);
}

TEST_CASE("Core results service: runs, summary with the sign-off gates, metrics",
          "[cap:digital-flow-results][req:Run summary]") {
  dt::Scratch scratch;
  const fs::path spm = make_designs(scratch);
  hefesto::platform::LocalFileSystem files;
  CoreFlowResultsService service{files};

  const auto runs = service.runs(spm.string());
  REQUIRE(runs.size() == 1);
  CHECK(runs[0].tag == "fixture");
  CHECK(runs[0].state == RunState::lost);  // started outside Hefesto, summary not read (Q-DIGITAL-73)

  const auto summary = service.summary(RunHandle{spm.string(), "fixture"});
  REQUIRE(summary.has_value());
  CHECK(summary->run.tag == "fixture");
  CHECK(summary->run.state == RunState::succeeded);  // then decided from its folder (Q-DIGITAL-73, -67)
  CHECK(summary->run.librelane_version == "3.0.17");
  CHECK_FALSE(summary->final_dir.empty());
  REQUIRE_FALSE(summary->gates.empty());
  const auto drc = std::find_if(summary->gates.begin(), summary->gates.end(),
                                [](const GateRow& g) { return g.metric == "magic__drc_error__count"; });
  REQUIRE(drc != summary->gates.end());
  CHECK(drc->value == "0");
  CHECK(drc->result == GateResult::pass);

  const auto metrics = service.metrics(RunHandle{spm.string(), "fixture"});
  const auto iter = std::find_if(metrics.begin(), metrics.end(),
                                 [](const MetricValue& m) { return m.name == "route__drc_errors__iter:1"; });
  REQUIRE(iter != metrics.end());
  CHECK(iter->value == "4");
  CHECK(iter->dimensions == std::vector<std::pair<std::string, std::string>>{{"iter", "1"}});

  CHECK_FALSE(service.summary(RunHandle{spm.string(), "missing"}).has_value());
}

TEST_CASE("Core results service: status words", "[cap:digital-flow-results][req:Run summary]") {
  CHECK(run_state_of("completed with errors") == RunState::completed_with_errors);
  CHECK(run_state_of("cancelled") == RunState::cancelled);
  CHECK_FALSE(run_state_of("unknown").has_value());
}

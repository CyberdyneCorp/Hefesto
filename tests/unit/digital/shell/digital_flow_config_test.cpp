// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Flow Designs list and the configuration editor's view models
// (openspec/changes/m10-digital-flow task 10.2) over a fake CONFIG service.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "fake_flow_service.hpp"
#include "hefesto/shell/digital_flow_config_model.hpp"

namespace sd = hefesto::shell::digital;
using sd::test::FakeFlowConfigService;

#define DESIGN_REQ "[cap:digital-flow-run][req:Design directory and configuration file]"
#define EDITOR_REQ "[cap:digital-flow-run][req:Configuration editor]"

namespace {

FakeFlowConfigService spm_service() {
  FakeFlowConfigService s;
  s.designs = {sd::FlowDesign{"spm", "/w/spm", {"/w/spm/config.yaml"}, "RUN_2026-11-06_14-03-09", sd::RunState::succeeded, false},
               sd::FlowDesign{"two", "/w/two", {"/w/two/config.json", "/w/two/config.yaml"}, {}, std::nullopt, false},
               sd::FlowDesign{"old", "/w/old", {"/w/old/config.tcl"}, {}, std::nullopt, true}};
  s.doc.path = "/w/spm/config.yaml";
  s.doc.format = sd::ConfigFormat::yaml;
  s.doc.entries = {{"DESIGN_NAME", "spm"},
                   {"FP_CORE_UTIL", "45"},
                   {"PNR_SDC_FILE", "dir::src/impl.sdc"},
                   {"MY_OWN_KEY", "1"},
                   {"pdk::sky130*", "{...}"}};
  s.doc.librelane_version = "3.0.17";
  s.doc.tested_version = true;
  s.entries = {sd::CatalogueEntry{"DESIGN_NAME", sd::KeyType::string, "str", "", "The design's top module.", {}},
               sd::CatalogueEntry{"FP_CORE_UTIL", sd::KeyType::number, "Decimal", "50", "Core utilization in %.\nMore.", {}},
               sd::CatalogueEntry{"PNR_SDC_FILE", sd::KeyType::path, "Path", "", "SDC for PnR.", {}},
               sd::CatalogueEntry{"CLOCK_PERIOD", sd::KeyType::number, "Decimal", "", "Clock period in ns.", {}},
               sd::CatalogueEntry{"RUN_LINTER", sd::KeyType::boolean, "bool", "true", "Run the linter.", {}},
               sd::CatalogueEntry{"pdk::sky130*", sd::KeyType::dictionary, "dict", "", "Conditional section.", {}}};
  return s;
}

const sd::ConfigRow* row(const std::vector<sd::ConfigRow>& rows, const std::string& key) {
  const auto it = std::find_if(rows.begin(), rows.end(), [&key](const sd::ConfigRow& r) { return r.key == key; });
  return it == rows.end() ? nullptr : &*it;
}

}  // namespace

TEST_CASE("Flow Designs rows: configuration, last status, active run; a picker for several files", DESIGN_REQ) {
  FakeFlowConfigService s = spm_service();
  sd::DigitalFlowDesignsModel m(s);
  m.refresh();
  const auto rows = m.rows();
  REQUIRE(rows.size() == 3);
  CHECK(rows[0].config == "config.yaml");
  CHECK(rows[0].status == "● succeeded · RUN_2026-11-06_14-03-09");
  CHECK(rows[1].config == "2 configurations");
  CHECK(rows[1].status == "never run");
  CHECK(rows[2].config == "config.tcl · read-only");
  CHECK(rows[2].status == "◆ running");
  m.select("spm");
  CHECK(m.config_choices().empty());
  CHECK(m.config_to_open() == std::optional<std::string>{"/w/spm/config.yaml"});
  m.select("two");
  CHECK(m.config_choices().size() == 2);
  CHECK_FALSE(m.config_to_open().has_value());  // the user picks first
  CHECK_FALSE(m.choose_config("/w/spm/config.yaml"));
  CHECK(m.choose_config("/w/two/config.yaml"));
  CHECK(m.config_to_open() == std::optional<std::string>{"/w/two/config.yaml"});
}

TEST_CASE("New flow design: fields are checked before the service writes anything", DESIGN_REQ) {
  FakeFlowConfigService s = spm_service();
  sd::DigitalFlowDesignsModel m(s);
  m.refresh();
  sd::NewDesignRequest r{"/w", "counter", "src/counter.v", "clk", "fast", sd::ConfigFormat::json};
  CHECK_FALSE(m.create(r).ok);
  CHECK(s.created.empty());
  r.clock_period = "10";
  REQUIRE(m.create(r).ok);
  REQUIRE(s.created.size() == 1);
  CHECK(s.created[0] == r);
  REQUIRE(m.selected() != nullptr);
  CHECK(m.selected()->name == "counter");
  CHECK_FALSE(sd::DigitalFlowDesignsModel::new_design_error({"/w", "a/b", "x.v", "clk", "10", {}}).empty());
}

TEST_CASE("key table: value text, type, default and documentation from the catalogue", EDITOR_REQ) {
  FakeFlowConfigService s = spm_service();
  sd::DigitalFlowConfigModel m(s);
  REQUIRE(m.open("/w/spm", "/w/spm/config.yaml"));
  CHECK(m.title() == "spm · config.yaml");
  CHECK(m.banner().empty());
  CHECK(m.catalogue_note() == "Types and documentation from LibreLane 3.0.17.");
  const auto rows = m.rows();
  REQUIRE(rows.size() == 5);  // document order
  CHECK(rows[1].key == "FP_CORE_UTIL");
  CHECK(rows[1].value == "45");
  CHECK(rows[1].type == "Decimal");
  CHECK(rows[1].default_value == "50");
  CHECK(rows[1].documentation == "Core utilization in %.");
  CHECK(row(rows, "PNR_SDC_FILE")->value == "dir::src/impl.sdc");  // shown as written, never evaluated
  CHECK(row(rows, "MY_OWN_KEY")->mark == "▲ unknown key");          // a warning, not an error
  m.set_show_catalogue(true);
  const auto all = m.rows();
  REQUIRE(row(all, "CLOCK_PERIOD") != nullptr);
  CHECK_FALSE(row(all, "CLOCK_PERIOD")->in_document);
  m.set_filter("clock");
  CHECK(m.rows().size() == 1);
  m.select("FP_CORE_UTIL");
  REQUIRE(m.detail().has_value());
  CHECK(m.detail()->documentation == "Core utilization in %.\nMore.");
}

TEST_CASE("Wrong type: Save is refused and the expected type is named", EDITOR_REQ) {
  FakeFlowConfigService s = spm_service();
  sd::DigitalFlowConfigModel m(s);
  REQUIRE(m.open("/w/spm", "/w/spm/config.yaml"));
  const auto problem = m.edit("CLOCK_PERIOD", "fast");
  REQUIRE(problem.has_value());
  CHECK(problem->code == "DIGITAL-CONFIG-003");
  CHECK(problem->message.find("expects a number (Decimal)") != std::string::npos);
  CHECK_FALSE(m.can_save());
  CHECK_FALSE(m.save().ok);
  CHECK(s.set_calls.empty());
  CHECK(s.saves == 0);
  CHECK(row(m.rows(), "CLOCK_PERIOD")->mark.rfind("■ ", 0) == 0);
  CHECK_FALSE(m.edit("CLOCK_PERIOD", "10").has_value());  // corrected
  CHECK(m.can_save());
}

TEST_CASE("Editing one key keeps an expression: one set_value per edited key, then one save", EDITOR_REQ) {
  FakeFlowConfigService s = spm_service();
  sd::DigitalFlowConfigModel m(s);
  REQUIRE(m.open("/w/spm", "/w/spm/config.yaml"));
  CHECK_FALSE(m.edit("FP_CORE_UTIL", "40").has_value());
  CHECK_FALSE(m.edit("PNR_SDC_FILE", "dir::src/other.sdc").has_value());  // expressions pass any type
  CHECK_FALSE(m.edit("RUN_LINTER", "ref::$OTHER").has_value());
  REQUIRE(m.can_save());
  REQUIRE(m.save().ok);
  REQUIRE(s.set_calls.size() == 3);
  CHECK(s.set_calls[0] == std::pair<std::string, std::string>{"FP_CORE_UTIL", "40"});
  CHECK(s.saves == 1);
  CHECK_FALSE(m.dirty());
  CHECK(row(m.rows(), "FP_CORE_UTIL")->value == "40");
  CHECK(row(m.rows(), "RUN_LINTER")->in_document);  // a new key is appended at the end
}

TEST_CASE("a refusal from the document stops the save before writing", EDITOR_REQ) {
  FakeFlowConfigService s = spm_service();
  s.refuse_keys = {"FP_CORE_UTIL"};
  sd::DigitalFlowConfigModel m(s);
  REQUIRE(m.open("/w/spm", "/w/spm/config.yaml"));
  (void)m.edit("FP_CORE_UTIL", "40");
  CHECK_FALSE(m.save().ok);
  CHECK(s.saves == 0);
  CHECK(m.dirty());
}

TEST_CASE("Tcl and unsupported YAML open read-only with the banner; still launchable", EDITOR_REQ) {
  FakeFlowConfigService s = spm_service();
  s.doc.read_only = sd::Finding{"DIGITAL-CONFIG-028", sd::Severity::warning, "config.yaml line 4: anchor (&base)."};
  sd::DigitalFlowConfigModel m(s);
  REQUIRE(m.open("/w/spm", "/w/spm/config.yaml"));
  CHECK(m.read_only());
  CHECK(m.banner().find("DIGITAL-CONFIG-028") != std::string::npos);
  CHECK(m.banner().find("can still be launched") != std::string::npos);
  const auto refused = m.edit("FP_CORE_UTIL", "40");
  REQUIRE(refused.has_value());
  CHECK(refused->code == "DIGITAL-CONFIG-028");
  CHECK_FALSE(m.dirty());
  CHECK_FALSE(m.can_save());
}

TEST_CASE("an untested version shows no types and flags no unknown keys", EDITOR_REQ) {
  FakeFlowConfigService s = spm_service();
  s.doc.librelane_version = "3.1.0";
  s.doc.tested_version = false;
  sd::DigitalFlowConfigModel m(s);
  REQUIRE(m.open("/w/spm", "/w/spm/config.yaml"));
  CHECK(m.catalogue_note().find("not a tested version") != std::string::npos);
  for (const sd::ConfigRow& r : m.rows()) {
    CHECK(r.type.empty());
    CHECK(r.mark.empty());
  }
  CHECK_FALSE(m.edit("CLOCK_PERIOD", "fast").has_value());  // no type to check against
}

TEST_CASE("a configuration that cannot be read returns its finding", EDITOR_REQ) {
  FakeFlowConfigService s = spm_service();
  s.open_fails = true;
  sd::DigitalFlowConfigModel m(s);
  CHECK_FALSE(m.open("/w/spm", "/w/spm/config.yaml"));
  REQUIRE(m.findings().size() == 1);
  CHECK(m.findings()[0].code == "DIGITAL-CONFIG-001");
}

TEST_CASE("value checks per type", EDITOR_REQ) {
  const sd::CatalogueEntry number{"N", sd::KeyType::number, "Decimal", "", "", {}};
  const sd::CatalogueEntry integer{"I", sd::KeyType::integer, "int", "", "", {}};
  const sd::CatalogueEntry boolean{"B", sd::KeyType::boolean, "bool", "", "", {}};
  const sd::CatalogueEntry list{"L", sd::KeyType::list, "List", "", "", {}};
  const sd::CatalogueEntry choice{"C", sd::KeyType::choice, "Literal", "", "", {"Classic", "Chip"}};
  CHECK_FALSE(sd::check_value("N", &number, "-1.5").has_value());
  CHECK(sd::check_value("N", &number, "1.2.3").has_value());
  CHECK(sd::check_value("I", &integer, "1.5").has_value());
  CHECK_FALSE(sd::check_value("B", &boolean, "false").has_value());
  CHECK(sd::check_value("B", &boolean, "yes").has_value());
  CHECK_FALSE(sd::check_value("L", &list, "[\"a\"]").has_value());
  CHECK(sd::check_value("L", &list, "a").has_value());
  CHECK_FALSE(sd::check_value("C", &choice, "\"Chip\"").has_value());
  CHECK(sd::check_value("C", &choice, "Other").has_value());
  CHECK_FALSE(sd::check_value("X", nullptr, "anything").has_value());
  CHECK(sd::is_preprocessor_expression("\"pdk_dir::libs.ref\""));
  CHECK_FALSE(sd::is_preprocessor_expression("src/dir::x"));
}

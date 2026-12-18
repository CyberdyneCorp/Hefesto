// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Export Macro dialog and the LVS evidence lines (openspec/changes/
// m10-digital-flow task 13.4; board DigitalResults pin 6): the view model
// over a fake MacroExportService (LEF option, SPICE option, pre-export
// errors and warnings, the folder-exists refusal DIGITAL-EXPORT-005 before
// the write, desktop only), and the core adapter on a real session (the
// plan, the `block export` line, the package written once).
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/shell/digital_export_core_service.hpp"
#include "hefesto/shell/digital_export_model.hpp"
#include "place/place_fixture.hpp"

using namespace hefesto::shell::digital;
namespace db = hefesto::db;
using hefesto::digital::test::PlaceSession;

#define EXPORT_REQ "[cap:digital-flow-mixed-signal][req:Export for top-level digital flows]"
#define CHECKS_REQ "[cap:digital-flow-mixed-signal][req:Pre-export pin checks]"
#define PLATFORM_REQ "[cap:digital-flow-mixed-signal][req:Platform availability]"
#define LVS_REQ "[cap:digital-flow-mixed-signal][req:LVS with black-boxed blocks]"

namespace {

class FakeExportService final : public MacroExportService {
 public:
  MacroExportPlan answer{{"gds/ldo.gds", "lef/ldo.lef", "vh/ldo.vh", "macro.json"}, {}, false};
  std::vector<MacroExportRequest> plans;
  std::vector<MacroExportRequest> writes;
  std::vector<std::string> lines;

  std::string edit_cell() override { return "ldo"; }
  MacroExportPlan plan(const MacroExportRequest& r) override {
    plans.push_back(r);
    return answer;
  }
  ServiceResult write(const MacroExportRequest& r) override {
    writes.push_back(r);
    return {};
  }
  std::vector<std::string> evidence(const std::string&) override { return lines; }
};

}  // namespace

TEST_CASE("Export Macro: options make the block export line; Check plans, Export writes once", EXPORT_REQ) {
  FakeExportService service;
  DigitalExportModel model{service};
  model.open();
  CHECK(model.request().cell == "ldo");
  model.set_folder("/out dir");
  CHECK(model.command() == "block export ldo {/out dir}");
  model.set_lef_mode(LefMode::pin_only);
  model.set_spice_file("/x/ldo.spice");
  model.set_supply_nets("vccd1, vssd1");
  CHECK(model.command() == "block export ldo {/out dir} -pinonly -spice /x/ldo.spice -supply vccd1 -supply vssd1");
  model.set_lef_mode(LefMode::full);
  CHECK(model.command().find(" -full ") != std::string::npos);
  CHECK_FALSE(model.can_export());  // not checked yet
  model.check();
  REQUIRE(service.plans.size() == 1);
  CHECK(service.plans[0].supply_nets == std::vector<std::string>{"vccd1", "vssd1"});
  CHECK(model.package_lines().front() == "/out dir/ldo/gds/ldo.gds");
  CHECK(model.can_export());
  CHECK(model.export_label() == "Export");
  CHECK(model.export_package().ok);
  CHECK(service.writes.size() == 1);
  CHECK_FALSE(model.can_export());  // written: check again before another export
  model.set_cell("other");
  CHECK_FALSE(model.checked());
}

TEST_CASE("Export Macro: pre-export errors stop the export; warnings are listed and counted", CHECKS_REQ) {
  FakeExportService service;
  service.answer.findings = {Finding{"DIGITAL-EXPORT-004", Severity::warning, "port en is not on the boundary"},
                             Finding{"DIGITAL-EXPORT-004", Severity::warning, "port vin has no direction"}};
  DigitalExportModel model{service};
  model.open();
  model.set_folder("/out");
  model.check();
  CHECK(model.can_export());
  CHECK(model.export_label() == "Export with 2 warnings");
  CHECK(model.finding_lines().size() == 2);
  service.answer.findings.push_back(Finding{"DIGITAL-EXPORT-002", Severity::error, "two ports named en"});
  model.check();
  CHECK_FALSE(model.can_export());
  CHECK_FALSE(model.export_package().ok);
  CHECK(service.writes.empty());
}

TEST_CASE("Export Macro: an existing package folder is refused before the write (DIGITAL-EXPORT-005)", EXPORT_REQ) {
  FakeExportService service;
  service.answer.folder_exists = true;
  DigitalExportModel model{service};
  model.open();
  model.set_folder("/out/");
  model.check();
  CHECK_FALSE(model.can_export());
  REQUIRE_FALSE(model.finding_lines().empty());
  CHECK(model.finding_lines().back() ==
        "■ DIGITAL-EXPORT-005 /out/ldo exists; choose another folder or remove it.");
}

TEST_CASE("Export Macro: desktop only, disabled in place on iPadOS", PLATFORM_REQ) {
  FakeExportService service;
  DigitalExportModel model{service, /*ipad=*/true};
  model.open();
  model.check();
  CHECK_FALSE(model.available());
  CHECK(service.plans.empty());
  CHECK_FALSE(model.can_export());
  CHECK(model.finding_lines().front().find("DIGITAL-BLOCK-011") != std::string::npos);
}

TEST_CASE("LVS evidence lines for the LVS panel", LVS_REQ) {
  FakeExportService service;
  CHECK(lvs_evidence_lines(service, "top").empty());
  service.lines = {"spm: design__lvs_error__count 0, magic__drc_error__count 0", "ldo: no sign-off evidence"};
  CHECK(lvs_evidence_lines(service, "top") ==
        std::vector<std::string>{"Block sign-off evidence:",
                                 "  spm: design__lvs_error__count 0, magic__drc_error__count 0",
                                 "  ldo: no sign-off evidence"});
}

namespace {

/// Cell `ldo` with ports vdd, vss (supply), en (input), vout (output) on the boundary.
void make_ldo(PlaceSession& s) {
  db::CellDef* cell = s.cell("ldo");
  s.paint(*cell, "metal2", db::Rect{0, 0, 4000, 2000});
  struct P {
    const char* name;
    db::PortClass c;
    db::PortUse use;
    db::Rect r;
  };
  const P ports[] = {{"vdd", db::PortClass::bidirectional, db::PortUse::power, db::Rect{0, 1600, 400, 2000}},
                     {"vss", db::PortClass::bidirectional, db::PortUse::ground, db::Rect{0, 0, 400, 400}},
                     {"en", db::PortClass::input, db::PortUse::signal, db::Rect{0, 800, 200, 1000}},
                     {"vout", db::PortClass::output, db::PortUse::signal, db::Rect{3800, 800, 4000, 1000}}};
  std::uint32_t index = 1;
  for (const P& p : ports) {
    s.paint(*cell, "metal1", p.r);
    db::Label l;
    l.text = p.name;
    l.type = s.type("metal1");
    l.rect = p.r;
    l.port_directions = db::kPortNorth | db::kPortEast | db::kPortSouth | db::kPortWest;
    l.port_class = p.c;
    l.port_use = p.use;
    l.port_index = index++;
    cell->labels().push_back(l);
  }
  db::recompute_bbox(*cell, true);
}

}  // namespace

TEST_CASE("Export Macro adapter: plan, the block export line, then the folder exists", EXPORT_REQ) {
  PlaceSession s;
  make_ldo(s);
  std::vector<std::string> lines;
  CoreMacroExportService service{s.editor, s.services.view().files, [&](const std::string& line) {
                                   lines.push_back(line);
                                   return s.run(line);
                                 }};
  DigitalExportModel model{service};
  model.open();
  CHECK(model.request().cell == "top");  // the edit cell by default
  model.set_cell("ldo");
  model.set_folder("/out");
  model.check();
  INFO((model.finding_lines().empty() ? std::string{} : model.finding_lines().front()));
  REQUIRE(model.can_export());
  CHECK(model.package_lines().front() == "/out/ldo/gds/ldo.gds");
  const ServiceResult written = model.export_package();
  INFO((written.findings.empty() ? std::string{} : written.findings.front().message));
  REQUIRE(written.ok);
  CHECK(lines == std::vector<std::string>{"block export ldo /out"});
  CHECK(s.services.view().files.exists("/out/ldo/macro.json"));
  model.check();
  CHECK_FALSE(model.can_export());
  CHECK(model.finding_lines().back().find("DIGITAL-EXPORT-005") != std::string::npos);
  CHECK(service.evidence("ldo").empty());  // no block under ldo
}

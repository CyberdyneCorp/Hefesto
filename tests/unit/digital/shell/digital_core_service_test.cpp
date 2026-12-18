// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The core adapter of DigitalBlockService against a real session over the
// block fixtures (openspec/changes/m10-digital-flow tasks 4.8 desktop part,
// 7.2, 7.3; design D4, D13): import planned and committed through the
// adapter, the Blocks list and inspector data, edits as `block ...` command
// lines (one undo group each), the off-grid refusal's nearest positions,
// and the project-open attachment hash check off the UI thread.
//
// Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "block/block_fixture.hpp"
#include "hefesto/shell/digital_block_inspector_model.hpp"
#include "hefesto/shell/digital_blocks_model.hpp"
#include "hefesto/shell/digital_core_service.hpp"
#include "hefesto/shell/digital_export_core_service.hpp"
#include "hefesto/shell/digital_import_model.hpp"
#include "hefesto/shell/digital_job_host.hpp"

namespace fs = std::filesystem;
namespace sd = hefesto::shell::digital;
using hefesto::digital::test::BlockSession;

#define ADAPTER_REQ "[cap:digital-flow-block-import][req:Import sources]"
#define ATTACH_REQ "[cap:digital-flow-block-import][req:Attached views]"
#define REP_REQ "[cap:digital-flow-block-import][req:Abstract and full representations]"
#define PLACE_REQ "[cap:digital-flow-mixed-signal][req:Placing block instances]"
#define SUPPLY_REQ "[cap:digital-flow-mixed-signal][req:Supply hookup]"

namespace {

struct AdapterSession {
  BlockSession s;
  std::vector<std::string> lines;  // the command lines the adapter ran
  sd::CoreDigitalBlockService service{s.editor(), [this](const std::string& line) {
                                        lines.push_back(line);
                                        return s.session.run(line);
                                      }};

  AdapterSession() { (void)service.open_project(s.project); }

  /// Plans (on this thread) and commits the import of fixture `name`.
  sd::ServiceResult import(const std::string& name) {
    sd::ImportRequest request;
    request.kind = sd::ImportSourceKind::run_final;
    request.path = s.fixture(name).string();
    const std::atomic<bool> cancel{false};
    const sd::PlanOutcome outcome = service.plan_import(request, {}, cancel);
    if (!outcome.plan) return sd::ServiceResult{false, outcome.findings};
    return service.commit_import(*outcome.plan);
  }

  hefesto::db::CellDef* top() {
    auto made = s.editor().cells.create("top", s.editor().technology->plane_count());
    REQUIRE(made.ok());
    made.value()->flags().available = true;
    s.editor().edit_cell = made.value();
    s.editor().edit_root = made.value();
    return made.value();
  }
};

bool has_code(const std::vector<sd::Finding>& findings, const std::string& code) {
  return std::any_of(findings.begin(), findings.end(), [&code](const sd::Finding& f) { return f.code == code; });
}

}  // namespace

TEST_CASE("adapter: import through plan_import and commit_import, then list and inspect", ADAPTER_REQ) {
  AdapterSession a;
  const sd::ServiceResult committed = a.import("spm_final");
  INFO((committed.findings.empty() ? std::string{} : committed.findings.front().message));
  REQUIRE(committed.ok);
  CHECK(fs::exists(a.s.project / "blocks" / "spm" / "block.json"));
  const auto blocks = a.service.list_blocks();
  REQUIRE(blocks.size() == 1);
  CHECK(blocks[0].name == "spm");
  CHECK(blocks[0].has_gds);
  CHECK(blocks[0].pdk == "sky130A");
  CHECK_FALSE(blocks[0].other_pdk);
  const auto detail = a.service.block_info("spm");
  REQUIRE(detail.has_value());
  CHECK(detail->source_kind == "run");
  CHECK_FALSE(detail->pins.empty());  // from the stored LEF, in LEF order
  const auto spef = std::find_if(detail->views.begin(), detail->views.end(),
                                 [](const sd::ViewFile& v) { return v.view == "spef"; });
  REQUIRE(spef != detail->views.end());
  CHECK(spef->corner == "nom_*");
  CHECK(spef->sha256.size() == 64);
  const auto metric = std::find_if(detail->metrics.begin(), detail->metrics.end(),
                                   [](const sd::BlockMetric& m) { return m.name == "design__instance__count"; });
  REQUIRE(metric != detail->metrics.end());
  CHECK(metric->value == "42");
  CHECK_FALSE(a.service.block_info("nope").has_value());
}

TEST_CASE("adapter: a refused plan returns the core's diagnostic and keeps no plan", ADAPTER_REQ) {
  AdapterSession a;
  sd::ImportRequest request;
  request.kind = sd::ImportSourceKind::macro;
  request.path = (a.s.fixture("macros") / "no_lef.json").string();
  const std::atomic<bool> cancel{false};
  const sd::PlanOutcome outcome = a.service.plan_import(request, {}, cancel);
  CHECK_FALSE(outcome.plan.has_value());
  CHECK(has_code(outcome.findings, "DIGITAL-BLOCK-001"));
  CHECK_FALSE(a.service.commit_import(sd::ImportPlanView{}).ok);  // nothing kept to commit
}

TEST_CASE("adapter: the import sheet plans on the job host's worker over the project snapshot", ADAPTER_REQ) {
  AdapterSession a;
  sd::DigitalJobHost host;
  sd::DigitalImportModel model(a.service, host);
  model.set_source(sd::ImportSourceKind::run_final);
  model.set_path(a.s.fixture("spm_final").string());
  REQUIRE(model.plan());
  host.wait();
  REQUIRE(model.phase() == sd::ImportPhase::planned);
  CHECK(model.command().rfind("block import ", 0) == 0);
  REQUIRE(model.commit().ok);
  CHECK(a.service.list_blocks().size() == 1);
}

TEST_CASE("adapter: a representation switch is one `block representation` line, undone in one step", REP_REQ) {
  AdapterSession a;
  REQUIRE(a.import("spm_final").ok);
  sd::DigitalBlocksModel panel(a.service);
  panel.refresh();
  panel.select("spm");
  REQUIRE(panel.switch_representation(sd::Representation::abstract).ok);
  REQUIRE(a.lines.size() == 1);
  CHECK(a.lines[0] == "block representation spm abstract");
  CHECK(a.service.list_blocks()[0].representation == sd::Representation::abstract);
  REQUIRE(a.s.session.run("undo").ok());
  CHECK(a.service.list_blocks()[0].representation == sd::Representation::full);
}

TEST_CASE("adapter: an off-grid placement returns the nearest positions; an on-grid one places", PLACE_REQ) {
  AdapterSession a;
  REQUIRE(a.import("spm_final").ok);
  a.top();
  CHECK(a.service.default_instance_name("spm") == "u_spm");
  sd::PlacementRequest off{"spm", "10.0025", "0", "N", "u_spm"};
  const sd::PlacementResult refused = a.service.place(off);
  CHECK_FALSE(refused.result.ok);
  CHECK(has_code(refused.result.findings, "DIGITAL-PLACE-001"));
  CHECK(refused.nearest.size() == 2);
  CHECK(a.service.instances().empty());
  const sd::PlacementResult placed = a.service.place(sd::PlacementRequest{"spm", "10", "0", "N", "u_spm"});
  INFO((placed.result.findings.empty() ? std::string{} : placed.result.findings.front().message));
  REQUIRE(placed.result.ok);
  CHECK(a.lines.back() == "block place spm 10 0 N -name u_spm");
  CHECK(a.service.instances() == std::vector<std::string>{"u_spm"});
  CHECK(a.service.default_instance_name("spm") == "u_spm_1");
}

TEST_CASE("adapter: the nearest positions of DIGITAL-PLACE-001's text", PLACE_REQ) {
  const auto n = sd::nearest_positions(
      "The position (10.0025, 0) is not on the 0.005 um grid; the nearest positions are (10, 0) and (10.005, 0) um.");
  REQUIRE(n.size() == 2);
  CHECK(n[0] == std::pair<std::string, std::string>{"10", "0"});
  CHECK(n[1] == std::pair<std::string, std::string>{"10.005", "0"});
  CHECK(sd::nearest_positions("no positions here").empty());
}

TEST_CASE("adapter: supply map rows of a placed instance and the edit as one line", SUPPLY_REQ) {
  AdapterSession a;
  REQUIRE(a.import("spm_final").ok);
  a.top();
  REQUIRE(a.service.place(sd::PlacementRequest{"spm", "0", "0", "N", "u_spm"}).result.ok);
  const auto rows = a.service.supply_map("u_spm");
  for (const sd::SupplyEntry& e : rows) {
    CHECK((e.use == "power" || e.use == "ground"));
    CHECK(e.is_default);
  }
  CHECK(a.service.supply_map("missing").empty());
  if (!rows.empty()) {
    const auto r = a.service.set_supply_map(sd::SupplyEdit{"u_spm", {{rows[0].pin, "vdd_core"}}});
    CHECK(a.lines.back() == "block supply map u_spm " + rows[0].pin + " vdd_core");
    if (r.ok) CHECK_FALSE(a.service.supply_map("u_spm")[0].is_default);
  }
}

TEST_CASE("Modified attachment: the project-open hash check runs off the UI thread and marks the file",
          ATTACH_REQ) {
  AdapterSession a;
  REQUIRE(a.import("spm_final").ok);
  const auto before = a.service.block_info("spm");
  REQUIRE(before.has_value());
  const auto spef = std::find_if(before->views.begin(), before->views.end(),
                                 [](const sd::ViewFile& v) { return v.view == "spef"; });
  REQUIRE(spef != before->views.end());
  {
    std::ofstream out(a.s.project / "blocks" / "spm" / spef->path, std::ios::app);
    out << "* edited after import\n";
  }
  sd::DigitalJobHost host;
  std::vector<sd::HashMismatch> found;
  std::thread::id worker;
  std::vector<sd::Progress> progress;
  const fs::path project = a.s.project;
  REQUIRE(host.start(
      "Checking block attachments",
      [&](const sd::ProgressSink& sink, const std::atomic<bool>& cancel) {
        worker = std::this_thread::get_id();
        found = sd::check_attachment_hashes(project, sink, cancel);
      },
      [&progress](const sd::Progress& p) { progress.push_back(p); }, {}));
  host.wait();
  CHECK(worker != std::this_thread::get_id());
  REQUIRE(found.size() == 1);
  CHECK(found[0].block == "spm");
  CHECK(found[0].path == spef->path);
  CHECK(found[0].finding.code == "DIGITAL-BLOCK-009");
  const std::size_t warnings_before = a.service.list_blocks()[0].warnings;
  a.service.set_hash_findings(found);
  CHECK(a.service.list_blocks()[0].warnings == warnings_before + 1);
  const auto after = a.service.block_info("spm");
  REQUIRE(after.has_value());
  CHECK(has_code(after->findings, "DIGITAL-BLOCK-009"));
  const sd::InspectorView view = sd::inspector_view(*after);
  const auto marked = std::find_if(view.views.begin(), view.views.end(),
                                   [](const sd::InspectorViewRow& r) { return r.hash_mismatch; });
  REQUIRE(marked != view.views.end());
  CHECK(marked->hash.rfind("▲", 0) == 0);
  CHECK(a.s.store().find("spm") != nullptr);  // the block still loads
}

TEST_CASE("the hash check stops between blocks when cancelled", ATTACH_REQ) {
  AdapterSession a;
  REQUIRE(a.import("spm_final").ok);
  const std::atomic<bool> cancel{true};
  CHECK(sd::check_attachment_hashes(a.s.project, {}, cancel).empty());
}

// Regression (m10-digital-flow round 3, task 16.3): without a command runner
// the adapter answered CORE-NOTIMPL-012, which CORE retires; an edit now
// fails with CMD-SESSION-001 naming the line, and nothing is run.
TEST_CASE("an edit without a command runner fails with CMD-SESSION-001", REP_REQ) {
  BlockSession s;
  sd::CoreDigitalBlockService service{s.editor(), {}};
  (void)service.open_project(s.project);
  const sd::ServiceResult r = service.set_representation("spm", sd::Representation::full);
  CHECK_FALSE(r.ok);
  REQUIRE_FALSE(r.findings.empty());
  CHECK(r.findings[0].code == "CMD-SESSION-001");
  CHECK(r.findings[0].message.find("block representation spm full") != std::string::npos);
}

TEST_CASE("microns text of internal units is exact decimal", SUPPLY_REQ) {
  CHECK(sd::microns_text(100, 10, 1) == "1");
  CHECK(sd::microns_text(2001, 5, 1) == "10.005");
  CHECK(sd::microns_text(-1, 10, 2) == "-0.005");  // a half unit (the centre of an odd box)
  CHECK(sd::microns_text(0, 10, 1) == "0");
  CHECK(sd::microns_text(1, 1, 3) == "0.000333");  // not terminating: six decimals
}

TEST_CASE("adapter: PDN entries, the selected block instance and the LVS evidence of a placed block", SUPPLY_REQ) {
  AdapterSession a;
  REQUIRE(a.import("spm_final").ok);
  a.top();
  CHECK_FALSE(a.service.selected_instance().has_value());
  REQUIRE(a.service.place(sd::PlacementRequest{"spm", "0", "0", "N", "u_spm"}).result.ok);
  std::vector<sd::Finding> warnings;
  const auto entries = a.service.pdn_entries(warnings);
  REQUIRE_FALSE(entries.empty());
  CHECK(entries[0].find("u_spm") != std::string::npos);
  REQUIRE(a.s.session.run("select cell u_spm").ok());
  CHECK(a.service.selected_instance() == std::optional<std::string>{"u_spm"});
  REQUIRE(a.s.session.run("box 0 0 10 10").ok());
  CHECK(a.service.box_center_um().has_value());
  CHECK(a.service.stored_path("spm", "../x").empty());
  CHECK(a.service.stored_path("spm", "lef/spm.lef").ends_with("blocks/spm/lef/spm.lef"));
  sd::CoreMacroExportService exporter{a.s.editor(), a.s.store().files(), {}};
  const auto evidence = sd::lvs_evidence_lines(exporter, "");
  REQUIRE(evidence.size() == 2);
  CHECK(evidence[1].rfind("  spm: ", 0) == 0);
}

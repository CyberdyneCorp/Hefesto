// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// export_package end to end (openspec/changes/m13-tapeout-shuttle tasks.md
// 7.1-7.3, 8.4, 8.5): a Tiny Tapeout export into a template clone, the GDS
// read back, the LEF power pins, assembly through the ports (existing
// cells, draft, the scratch cell of an available port, the Chip-on-Board
// identification cells), cancellation, determinism and the stub sign-off.
//
// Owner: PACKAGE.

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"
#include "hefesto/tapeout/shuttle/package/export.hpp"
#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"
#include "hefesto/tapeout/shuttle/package/validate/gds_scan.hpp"
#include "hefesto/tapeout/shuttle/package/views/assemble.hpp"
#include "hefesto/tapeout/shuttle/package/views/layout.hpp"
#include "hefesto/tapeout/shuttle/ports/scripted_ports.hpp"
#include "package_fixture.hpp"

using namespace shuttle_package_test;

namespace {

constexpr const char* kInfoYaml =
    "# Tiny Tapeout project information\n"
    "project:\n"
    "  title: \"Hefesto inverter\"   # keep this comment\n"
    "  author: \"Hefesto\"\n"
    "  discord: \"\"\n"
    "  description: \"An inverter chain\"\n"
    "  language: \"Verilog\"\n"
    "  clock_hz: 0\n"
    "  tiles: \"1x1\"\n"
    "  top_module: \"tt_um_example\"\n"
    "  source_files:\n"
    "    - \"project.v\"\n"
    "pinout:\n"
    "  ui[0]: \"\"\n  ui[1]: \"\"\n  ui[2]: \"\"\n  ui[3]: \"\"\n  ui[4]: \"\"\n  ui[5]: \"\"\n  ui[6]: \"\"\n  ui[7]: \"\"\n"
    "  uo[0]: \"\"\n  uo[1]: \"\"\n  uo[2]: \"\"\n  uo[3]: \"\"\n  uo[4]: \"\"\n  uo[5]: \"\"\n  uo[6]: \"\"\n  uo[7]: \"\"\n"
    "  uio[0]: \"\"\n  uio[1]: \"\"\n  uio[2]: \"\"\n  uio[3]: \"\"\n  uio[4]: \"\"\n  uio[5]: \"\"\n  uio[6]: \"\"\n"
    "  uio[7]: \"\"\n"
    "yaml_version: 6\n";

/// A clone of the Tiny Tapeout template: info.yaml, docs/info.md, .github/.
void make_clone(const fs::path& folder) {
  write_file(folder / "info.yaml", kInfoYaml);
  write_file(folder / "docs/info.md", "## How it works\n");
  write_file(folder / ".github/workflows/gds.yaml", "name: gds\n");
  write_file(folder / ".github/workflows/test.yaml", "name: test\n");
}

shuttle::ExportRequest tt_request(const fs::path& folder) {
  shuttle::ExportRequest r;
  r.profile = builtin("tinytapeout-sky130A");
  r.top = "tt_um_x";
  r.folder = folder;
  r.ports = shuttle::stub_ports();
  return r;
}

}  // namespace

TEST_CASE("Export into template clone", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);  // no compat branch: the same package in both modes
    const Scratch s;
    Session session{compat};
    session.tt_top("tt_um_x");
    make_clone(s / "clone");
    const std::string github = read_file(s / "clone/.github/workflows/gds.yaml");
    auto result = shuttle::export_package(tt_request(s / "clone"), session.ed);
    REQUIRE(result.ok());
    const shuttle::ExportResult& r = result.value();
    CHECK(r.target == shuttle::TargetKind::template_clone);
    CHECK(r.files == std::vector<std::string>{"docs/info.md", "gds/tt_um_x.gds", "info.yaml", "lef/tt_um_x.lef",
                                              "src/project.v"});
    CHECK(tree(s / "clone") == std::vector<std::string>{".github/workflows/gds.yaml", ".github/workflows/test.yaml",
                                                        "MANIFEST.sha256", "docs/info.md", "gds/tt_um_x.gds",
                                                        "info.yaml", "lef/tt_um_x.lef", "src/project.v"});
    CHECK(read_file(s / "clone/.github/workflows/gds.yaml") == github);
    CHECK(read_file(s / "clone/docs/info.md") == "## How it works\n");
    // info.yaml: only top_module changed; the comment is kept.
    const std::string info = read_file(s / "clone/info.yaml");
    CHECK(info.find("top_module: \"tt_um_x\"") != std::string::npos);
    CHECK(info.find("# keep this comment") != std::string::npos);
    CHECK(r.manifest_sha256 == shuttle::sha256_hex(read_file(s / "clone/MANIFEST.sha256")));
    // Stub sign-off: never ready, every item not-run, exit status 1.
    CHECK_FALSE(r.readiness.ready);
    CHECK(r.readiness.exit_status == shuttle::kExitNotReady);
    CHECK(r.signoff.reason == shuttle::kSignoffUnavailable);
    for (const auto& item : r.signoff.items) {
      CHECK((item.result == shuttle::CheckResult::not_run || item.result == shuttle::CheckResult::external));
    }
  }
}

TEST_CASE("the package GDS is read back with the top, 1 nm units and no wall clock",
          "[cap:tapeout-shuttle-packages][req:Final layout assembly]") {
  const Scratch s;
  Session session;
  session.tt_top("tt_um_x");
  make_clone(s / "a");
  REQUIRE(shuttle::export_package(tt_request(s / "a"), session.ed).ok());
  const std::string gds = read_file(s / "a/gds/tt_um_x.gds");
  auto scan = shuttle::scan_gds(gds);
  REQUIRE(scan.ok());
  CHECK(scan.value().tops() == std::vector<std::string>{"tt_um_x"});
  CHECK(scan.value().reference_count("inv") == 1);
  CHECK(scan.value().database_unit_m == 1e-9);
  CHECK(scan.value().all_layers().contains({68, 20}));
  CHECK(scan.value().all_layers().contains({69, 20}));
  // Byte-identical across exports (dates fixed, Q-TAPEOUT-162), also as .zip.
  make_clone(s / "b");
  auto again = tt_request(s / "b");
  again.zip = s / "b.zip";
  auto first_zip = tt_request(s / "c");
  make_clone(s / "c");
  first_zip.zip = s / "c.zip";
  REQUIRE(shuttle::export_package(again, session.ed).ok());
  REQUIRE(shuttle::export_package(first_zip, session.ed).ok());
  CHECK(read_file(s / "b/gds/tt_um_x.gds") == gds);
  CHECK(read_file(s / "b.zip") == read_file(s / "c.zip"));
  const auto entries = unzip(read_file(s / "b.zip"));
  CHECK(entries.size() == 6);
  CHECK(entries.at("MANIFEST.sha256") == read_file(s / "b/MANIFEST.sha256"));
  CHECK(entries.at("gds/tt_um_x.gds") == gds);
}

TEST_CASE("the LEF abstract marks the power pins and the black box has the template ports",
          "[cap:tapeout-shuttle-packages][req:Generated companion views]") {
  const Scratch s;
  Session session;
  session.tt_top("tt_um_x");
  make_clone(s / "p");
  REQUIRE(shuttle::export_package(tt_request(s / "p"), session.ed).ok());
  const std::string lef = read_file(s / "p/lef/tt_um_x.lef");
  CHECK(lef.find("MACRO tt_um_x") != std::string::npos);
  const auto vgnd = lef.find("PIN VGND");
  REQUIRE(vgnd != std::string::npos);
  CHECK(lef.substr(vgnd, 60).find("USE GROUND ;") != std::string::npos);
  const auto vdpwr = lef.find("PIN VDPWR");
  REQUIRE(vdpwr != std::string::npos);
  CHECK(lef.substr(vdpwr, 60).find("USE POWER ;") != std::string::npos);
  const std::string verilog = read_file(s / "p/src/project.v");
  CHECK(verilog.find("module tt_um_x (") != std::string::npos);
  CHECK(verilog.find("input  wire [7:0] ui_in,") < verilog.find("output wire [7:0] uo_out,"));
  CHECK(verilog.find("inout  wire       VDPWR\n") != std::string::npos);
}

TEST_CASE("a cancelled export leaves no manifest and no temporary file", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  const Scratch s;
  Session session;
  session.tt_top("tt_um_x");
  make_clone(s / "x");
  std::atomic<bool> flag{false};
  auto request = tt_request(s / "x");
  request.cancel.flag = &flag;
  request.progress = [&flag](std::string_view stage) {
    if (stage == shuttle::kStageWriting) {
      flag = true;
    }
  };
  auto result = shuttle::export_package(request, session.ed);
  REQUIRE_FALSE(result.ok());
  CHECK(result.error().code == "TAPEOUT-SHUTTLE-327");
  for (const std::string& path : tree(s / "x")) {
    CHECK(path.find(".hefesto-tmp") == std::string::npos);
    CHECK(path != "MANIFEST.sha256");
  }
  CHECK_FALSE(fs::exists(s / "x/gds/tt_um_x.gds"));
}

TEST_CASE("an export into a refused folder or with a bad metadata writes nothing",
          "[cap:tapeout-shuttle-packages][req:Shuttle export command]") {
  const Scratch s;
  Session session;
  session.tt_top("tt_um_x");
  write_file(s / "mine/notes.txt", "keep");
  auto refused = shuttle::export_package(tt_request(s / "mine"), session.ed);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "TAPEOUT-SHUTTLE-302");
  CHECK(tree(s / "mine") == std::vector<std::string>{"notes.txt"});
  // VAPWR without analog pins stops before any file is written.
  make_clone(s / "vapwr");
  auto request = tt_request(s / "vapwr");
  request.metadata = {{"project.uses_vapwr", "true"}, {"project.analog_pins", "0"}};
  auto vapwr = shuttle::export_package(request, session.ed);
  REQUIRE_FALSE(vapwr.ok());
  CHECK(vapwr.error().text.find("Projects with VAPWR power need at least one analog pin") != std::string::npos);
  CHECK_FALSE(fs::exists(s / "vapwr/gds"));
  // A top that breaks the profile's top rule.
  auto bad = tt_request(s / "e");
  bad.top = "inv";
  CHECK(shuttle::export_package(bad, session.ed).error().code == "TAPEOUT-SHUTTLE-311");
  auto missing = tt_request(s / "e");
  missing.top = "tt_um_absent";
  CHECK(shuttle::export_package(missing, session.ed).error().code == "TAPEOUT-SHUTTLE-310");
}

TEST_CASE("a re-export into a previous export reports files no longer listed", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  const Scratch s;
  Session session;
  session.tt_top("tt_um_x");
  make_clone(s / "r");
  REQUIRE(shuttle::export_package(tt_request(s / "r"), session.ed).ok());
  write_file(s / "r/MANIFEST.sha256", read_file(s / "r/MANIFEST.sha256") + std::string(64, 'a') + "  old/file.txt\n");
  auto again = shuttle::export_package(tt_request(s / "r"), session.ed);
  REQUIRE(again.ok());
  CHECK(again.value().target == shuttle::TargetKind::previous_export);
  bool reported = false;
  for (const auto& d : again.value().warnings) {
    reported = reported || (d.code == "TAPEOUT-SHUTTLE-305" && d.text.find("old/file.txt") != std::string::npos);
  }
  CHECK(reported);
}

TEST_CASE("Missing CoB marker", "[cap:tapeout-shuttle-packages][req:Final layout assembly]") {
  Session session;
  db::CellDef& seal = session.cell("gf180mcu_ws_sealring");
  db::CellDef& fill = session.cell("chip_FILL");
  db::CellDef& top = session.cell("chip_top");
  session.place(top, seal, "seal");
  session.place(top, fill, "fill");
  for (const char* id : {"gf180mcu_ws_ip__qrcode_id", "gf180mcu_ws_ip__shuttle_id", "gf180mcu_ws_ip__project_id"}) {
    session.place(top, session.cell(id), std::string{id} + "_0");
  }
  shuttle::AssemblyRequest request{builtin("waferspace-gf180mcu"), "chip_top", "", "0p5x1", "cob", false,
                                   shuttle::stub_ports()};
  auto r = shuttle::assemble_top(request, session.ed);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "TAPEOUT-SHUTTLE-313");
  CHECK(r.error().text.find("gf180mcu_ws_ip__marker") != std::string::npos);
  // Without Chip-on-Board the identification cells are not required.
  request.option.clear();
  CHECK(shuttle::assemble_top(request, session.ed).ok());
  // With the marker the assembly passes; used twice, it fails again.
  db::CellDef& marker = session.cell("gf180mcu_ws_ip__marker");
  session.place(top, marker, "marker_0");
  request.option = "cob";
  CHECK(shuttle::assemble_top(request, session.ed).ok());
  session.place(top, marker, "marker_1");
  CHECK(shuttle::assemble_top(request, session.ed).error().text.find("used 2 times") != std::string::npos);
}

TEST_CASE("assembly with unavailable ports: existing cells, refusal and draft", "[cap:tapeout-shuttle-packages][req:Final layout assembly]") {
  Session session;
  db::CellDef& top = session.cell("chip_top");
  shuttle::AssemblyRequest request{builtin("waferspace-gf180mcu"), "chip_top", "", "0p5x1", "", false,
                                   shuttle::stub_ports()};
  auto refused = shuttle::assemble_top(request, session.ed);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "TAPEOUT-SHUTTLE-001");
  request.draft = true;
  auto draft = shuttle::assemble_top(request, session.ed);
  REQUIRE(draft.ok());
  CHECK(draft.value().seal_ring_skipped);
  CHECK(draft.value().fill_skipped);
  REQUIRE(draft.value().warnings.size() == 2);
  CHECK(draft.value().warnings.front().code == "TAPEOUT-SHUTTLE-314");
  request.draft = false;
  session.place(top, session.cell("my_sealring"), "seal");
  auto fill_missing = shuttle::assemble_top(request, session.ed);
  REQUIRE_FALSE(fill_missing.ok());
  CHECK(fill_missing.error().code == "TAPEOUT-SHUTTLE-002");
  session.place(top, session.cell("chip_fill"), "fill");
  auto ok = shuttle::assemble_top(request, session.ed);
  REQUIRE(ok.ok());
  CHECK(ok.value().assembled_top == "chip_top");
  CHECK_FALSE(ok.value().scratch);
  CHECK(ok.value().fill == shuttle::FillFreshness::unknown);  // a cell of another layout matches the pattern
}

TEST_CASE("the assembly knows whether the design's own fill is stale", "[cap:tapeout-shuttle-packages][req:Final layout assembly]") {
  namespace fill = hefesto::tapeout::fill;
  Session session;
  db::CellDef& top = session.cell("chip_top");
  session.paint(top, session.m1, db::Rect{0, 0, 100, 100});
  session.place(top, session.cell("my_sealring"), "seal");
  session.place(top, session.cell("chip_top_fill"), "fill");
  shuttle::AssemblyRequest request{builtin("waferspace-gf180mcu"), "chip_top", "", "0p5x1", "", false,
                                   shuttle::stub_ports()};
  db::set_property(top, fill::kFillDigestProperty,
                   db::PropertyValue{fill::digest_property_value(fill::fill_digest(session.ed, top), "gf180mcu-native")});
  auto current = shuttle::assemble_top(request, session.ed);
  REQUIRE(current.ok());
  CHECK(current.value().fill == shuttle::FillFreshness::current);
  session.paint(top, session.m1, db::Rect{200, 0, 300, 100});
  auto stale = shuttle::assemble_top(request, session.ed);
  REQUIRE(stale.ok());
  CHECK(stale.value().fill == shuttle::FillFreshness::stale);
}

TEST_CASE("Standard-cell fillers do not pass the fill step", "[cap:tapeout-shuttle-packages][req:Final layout assembly]") {
  Session session;
  db::CellDef& core = session.cell("chip_core");
  session.paint(core, session.m1, db::Rect{0, 0, 100, 100});
  session.place(core, session.cell("my_sealring"), "seal");
  db::CellDef& filler = session.cell("gf180mcu_fd_sc_mcu7t5v0__fill_1");
  session.place(core, filler, "fill_0");
  session.place(core, filler, "fill_1");
  const std::vector<std::string> patterns{"*FILL*", "*fill*"};
  CHECK_FALSE(shuttle::has_own_fill(core, patterns));
  auto port = std::make_shared<shuttle::ScriptedFillPort>(true);
  shuttle::ShuttlePorts ports{std::make_shared<shuttle::StubSignoffPort>(), shuttle::stub_ports().seal_ring, port};
  shuttle::AssemblyRequest request{builtin("waferspace-gf180mcu"), "chip_top", "chip_core", "0p5x1", "", false, ports};
  auto filled = shuttle::assemble_top(request, session.ed);
  REQUIRE(filled.ok());
  CHECK(port->calls() == 1);
  CHECK(filled.value().fill == shuttle::FillFreshness::current);
  shuttle::discard_assembly(filled.value(), session.ed);
  // Without a port the patterns decide, as before.
  request.ports.fill = shuttle::stub_ports().fill;
  CHECK(shuttle::assemble_top(request, session.ed).ok());
  // A fill macro placed once is the design's fill, also when Hefesto did not make it.
  session.place(core, session.cell("foundry_FILL"), "macro");
  CHECK(shuttle::has_own_fill(core, patterns));
  request.ports.fill = port;
  auto own = shuttle::assemble_top(request, session.ed);
  REQUIRE(own.ok());
  CHECK(port->calls() == 1);
  CHECK(own.value().fill == shuttle::FillFreshness::unknown);
}

TEST_CASE("Stale fill stops the export", "[cap:tapeout-shuttle-packages][req:Final layout assembly]") {
  namespace fill = hefesto::tapeout::fill;
  Session session;
  db::CellDef& core = session.cell("chip_core");
  session.paint(core, session.m1, db::Rect{0, 0, 100, 100});
  session.place(core, session.cell("my_sealring"), "seal");
  session.place(core, session.cell("chip_core_fill"), "fill");
  auto port = std::make_shared<shuttle::ScriptedFillPort>(true);
  shuttle::ShuttlePorts ports{std::make_shared<shuttle::StubSignoffPort>(), shuttle::stub_ports().seal_ring, port};
  shuttle::AssemblyRequest request{builtin("waferspace-gf180mcu"), "chip_top", "chip_core", "0p5x1", "", false, ports};
  db::set_property(core, fill::kFillDigestProperty,
                   db::PropertyValue{fill::digest_property_value(fill::fill_digest(session.ed, core), "gf180mcu-native")});
  auto current = shuttle::assemble_top(request, session.ed);
  REQUIRE(current.ok());
  CHECK(current.value().fill == shuttle::FillFreshness::current);
  session.paint(core, session.m1, db::Rect{200, 0, 300, 100});
  for (const bool draft : {false, true}) {
    request.draft = draft;
    auto stale = shuttle::assemble_top(request, session.ed);
    REQUIRE_FALSE(stale.ok());
    CHECK(stale.error().code == "TAPEOUT-SHUTTLE-332");
    CHECK(stale.error().text.find("fillgen run") != std::string::npos);
  }
  CHECK(port->calls() == 0);
  CHECK(session.ed.cells.find("chip_top") == nullptr);
  CHECK(core.uses().size() == 2);  // the user's cell is not edited
}

TEST_CASE("an available port places into a scratch cell, never the user's", "[cap:tapeout-shuttle-packages][req:Final layout assembly]") {
  Session session;
  db::CellDef& core = session.cell("chip_core");
  session.paint(core, session.m1, db::Rect{0, 0, 100, 100});
  auto seal = std::make_shared<shuttle::ScriptedSealRingPort>(true);
  auto fill = std::make_shared<shuttle::ScriptedFillPort>(true);
  shuttle::ShuttlePorts ports{std::make_shared<shuttle::StubSignoffPort>(), seal, fill};
  shuttle::AssemblyRequest request{builtin("waferspace-gf180mcu"), "chip_top", "chip_core", "0p5x1", "", false, ports};
  auto r = shuttle::assemble_top(request, session.ed);
  REQUIRE(r.ok());
  CHECK(r.value().scratch);
  CHECK(r.value().assembled_top == "chip_top");
  CHECK(r.value().fill == shuttle::FillFreshness::current);  // the port made it
  CHECK(seal->placed_slots() == std::vector<std::string>{"0p5x1"});
  CHECK(fill->calls() == 1);
  db::CellDef* scratch = session.ed.cells.find("chip_top");
  REQUIRE(scratch != nullptr);
  REQUIRE(scratch->uses().size() == 1);
  CHECK(scratch->uses().front()->def == &core);
  CHECK(core.uses().empty());
  shuttle::discard_assembly(r.value(), session.ed);
  CHECK(session.ed.cells.find("chip_top") == nullptr);
  // The design cell may not already have the package top name (Q-TAPEOUT-157).
  request.design_cell = "chip_top";
  session.cell("chip_top");
  auto clash = shuttle::assemble_top(request, session.ed);
  REQUIRE_FALSE(clash.ok());
  CHECK(clash.error().code == "TAPEOUT-SHUTTLE-328");
}

TEST_CASE("glob_match", "[cap:tapeout-shuttle-packages][req:Final layout assembly]") {
  CHECK(shuttle::glob_match("tt_um_*", "tt_um_x"));
  CHECK_FALSE(shuttle::glob_match("tt_um_*", "tt_x"));
  CHECK(shuttle::glob_match("*seal_ring*", "my_seal_ring_cell"));
  CHECK(shuttle::glob_match("a?c", "abc"));
  CHECK_FALSE(shuttle::glob_match("a?c", "ac"));
  CHECK(shuttle::glob_match("*", ""));
  CHECK(shuttle::glob_match("**a*", "xxa"));
}

TEST_CASE("the OASIS, DEF and .mag views are produced in memory", "[cap:tapeout-shuttle-packages][req:Generated companion views]") {
  Session session;
  db::CellDef& top = session.tt_top("tt_um_x");
  const auto profile = builtin("chipfoundry-caravel");
  auto oas = shuttle::write_view(session.ed, top, shuttle::Generator::oas, profile);
  REQUIRE(oas.ok());
  CHECK(oas.value().bytes.starts_with("%SEMI-OASIS"));
  auto gz = shuttle::write_view(session.ed, top, shuttle::Generator::gds_gz, profile);
  REQUIRE(gz.ok());
  CHECK(static_cast<unsigned char>(gz.value().bytes[0]) == 0x1f);
  CHECK(shuttle::scan_gds(gz.value().bytes).value().tops() == std::vector<std::string>{"tt_um_x"});
  auto def = shuttle::write_view(session.ed, top, shuttle::Generator::def, profile);
  REQUIRE(def.ok());
  CHECK(def.value().bytes.find("DESIGN tt_um_x") != std::string::npos);
  auto mag = shuttle::write_view(session.ed, top, shuttle::Generator::mag, profile);
  REQUIRE(mag.ok());
  CHECK(mag.value().bytes.starts_with("magic\n"));
}

TEST_CASE("Symbolic link on the package path", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);  // the same rule in both modes (Q-TAPEOUT-161)
    const Scratch s;
    Session session{compat};
    session.tt_top("tt_um_x");
    make_clone(s / "clone");
    fs::create_directories(s / "elsewhere");
    fs::create_directory_symlink(s / "elsewhere", s / "clone/gds");
    auto result = shuttle::export_package(tt_request(s / "clone"), session.ed);
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().code == "TAPEOUT-SHUTTLE-303");
    CHECK(tree(s / "elsewhere").empty());
    CHECK_FALSE(fs::exists(s / "clone/src/project.v"));  // nothing written before the check
    CHECK(read_file(s / "clone/info.yaml") == kInfoYaml);
  }
}

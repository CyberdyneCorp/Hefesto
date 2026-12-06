// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// validate_package, one test per rule, and the wafer.space and IHP exports
// (openspec/changes/m13-tapeout-shuttle tasks.md 8.1, 8.2).
//
// Owner: PACKAGE.

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>
#include <vector>

#include "hefesto/tapeout/shuttle/package/export.hpp"
#include "hefesto/tapeout/shuttle/package/validate/validate.hpp"
#include "package_fixture.hpp"

using namespace shuttle_package_test;

namespace {

std::set<std::string> codes_of(const shuttle::ValidationReport& r) {
  std::set<std::string> out;
  for (const auto& d : r.messages) {
    out.insert(d.code);
  }
  return out;
}

/// A wafer.space chip with a seal-ring and a fill cell already in the layout.
void ws_chip(Session& session, bool marker) {
  db::CellDef& top = session.cell("chip_top");
  session.paint(top, session.m1, db::Rect{0, 0, 1000, 1000});
  session.place(top, session.cell("my_sealring"), "seal");
  session.place(top, session.cell("chip_FILL"), "fill");
  for (const char* id : {"gf180mcu_ws_ip__qrcode_id", "gf180mcu_ws_ip__shuttle_id", "gf180mcu_ws_ip__project_id"}) {
    session.place(top, session.cell(id), std::string{id} + "_0");
  }
  if (marker) {
    session.place(top, session.cell("gf180mcu_ws_ip__marker"), "marker_0");
  }
}

shuttle::ExportRequest ws_request(const fs::path& folder) {
  shuttle::ExportRequest r;
  r.profile = builtin("waferspace-gf180mcu");
  r.folder = folder;
  r.slot = "0p5x1";
  r.ports = shuttle::stub_ports();
  return r;
}

}  // namespace

TEST_CASE("a wafer.space export validates; each structural rule is reported", "[cap:tapeout-shuttle-packages][req:Reproduced program prechecks]") {
  const Scratch s;
  Session session;
  ws_chip(session, true);
  auto request = ws_request(s / "ws");
  request.layout_format = "gds.gz";
  request.option = "cob";
  auto exported = shuttle::export_package(request, session.ed);
  REQUIRE(exported.ok());
  CHECK(exported.value().files == std::vector<std::string>{"chip_top.gds.gz"});
  CHECK(exported.value().validation.empty());
  shuttle::ValidateOptions cob;
  cob.option = "cob";
  CHECK(shuttle::validate_package(request.profile, s / "ws", cob).clean());
  // Inferred top and format with no options.
  const auto inferred = shuttle::validate_package(request.profile, s / "ws");
  CHECK(inferred.top == "chip_top");
  CHECK(inferred.clean());
  // A forbidden layer in the written GDS.
  auto forbids_m1 = request.profile;
  forbids_m1.layers.forbidden.push_back(shuttle::LayerRef{"Metal1", 68, 20});
  CHECK(codes_of(shuttle::validate_package(forbids_m1, s / "ws", cob)).contains("TAPEOUT-SHUTTLE-322"));
  // A top whose layout file is not there.
  shuttle::ValidateOptions other;
  other.top = "other";
  CHECK(codes_of(shuttle::validate_package(request.profile, s / "ws", other)).contains("TAPEOUT-SHUTTLE-320"));
  // The layout file removed.
  fs::remove(s / "ws/chip_top.gds.gz");
  CHECK(codes_of(shuttle::validate_package(request.profile, s / "ws", cob)).contains("TAPEOUT-SHUTTLE-320"));
}

TEST_CASE("validate_package reports the top, the database unit and a malformed GDS", "[cap:tapeout-shuttle-packages][req:Reproduced program prechecks]") {
  const Scratch s;
  Session session;
  ws_chip(session, false);
  REQUIRE(shuttle::export_package(ws_request(s / "a"), session.ed).ok());
  const auto profile = builtin("waferspace-gf180mcu");
  shuttle::ValidateOptions cob;
  cob.option = "cob";
  CHECK(codes_of(shuttle::validate_package(profile, s / "a", cob)).contains("TAPEOUT-SHUTTLE-313"));
  // Renaming the file breaks the stem rule.
  fs::rename(s / "a/chip_top.gds", s / "a/chip.gds");
  shuttle::ValidateOptions top;
  top.top = "chip";
  CHECK(codes_of(shuttle::validate_package(profile, s / "a", top)).contains("TAPEOUT-SHUTTLE-321"));
  // A layout file that is not a GDS stream.
  write_file(s / "b/chip_top.gds", std::string{});
  CHECK(codes_of(shuttle::validate_package(profile, s / "b")).contains("TAPEOUT-SHUTTLE-324"));
  auto tt = builtin("tinytapeout-sky130A");
  CHECK(shuttle::check_top_rule(tt, "tt_um_a") == std::nullopt);
  CHECK(shuttle::check_top_rule(tt, "user_top")->code == "TAPEOUT-SHUTTLE-311");
  CHECK(shuttle::check_top_rule(builtin("chipfoundry-caravel"), "user_analog_project_wrapper") == std::nullopt);
  CHECK(shuttle::check_top_rule(builtin("ihp-openmpw"), "OPA1", "OPA2")->code == "TAPEOUT-SHUTTLE-311");
}

TEST_CASE("an IHP export writes the IP repository tree", "[cap:tapeout-shuttle-packages][req:IHP Open-Silicon-MPW metadata]") {
  const Scratch s;
  Session session;
  db::CellDef& top = session.cell("OPA1234");
  session.paint(top, session.m1, db::Rect{0, 0, 100, 100});
  session.place(top, session.cell("sealring_complete"), "seal");
  session.place(top, session.cell("OPA_filler"), "fill");
  write_file(s / "proj/README.md", "# OPA1234\n");
  write_file(s / "proj/OPA1234.spice", ".subckt OPA1234 a b\n.ends\n");
  shuttle::ExportRequest r;
  r.profile = builtin("ihp-openmpw");
  r.folder = s / "IHP__OPA1234";
  r.project_dir = s / "proj";
  r.netlist = s / "proj/OPA1234.spice";
  r.pdk_pin = "ihp-sg13g2@0123abcd";
  r.ports = shuttle::stub_ports();
  auto exported = shuttle::export_package(r, session.ed);
  REQUIRE(exported.ok());
  CHECK(exported.value().top == "OPA1234");
  CHECK(tree(s / "IHP__OPA1234") == std::vector<std::string>{"MANIFEST.sha256", "README.md", "doc/TRL-Analog.md",
                                                             "doc/info.json", "release/v.1.0.0/gds/OPA1234.gds",
                                                             "release/v.1.0.0/netlist/OPA1234.spice"});
  const std::string info = read_file(s / "IHP__OPA1234/doc/info.json");
  CHECK(info.find("\"pdk_version\": \"0123abcd\"") != std::string::npos);
  CHECK(info.find("\"design_type\": \"A\"") != std::string::npos);
  CHECK(exported.value().validation.empty());
  CHECK(read_file(s / "IHP__OPA1234/doc/TRL-Analog.md").starts_with("#"));
  // The optional release note had no source: skipped with an info.
  bool skipped = false;
  for (const auto& d : exported.value().warnings) {
    skipped = skipped || d.code == "TAPEOUT-SHUTTLE-326";
  }
  CHECK(skipped);
  // A layout top that differs from doc/info.json stops the next export.
  session.cell("opamp_top");
  r.top = "opamp_top";
  auto mismatch = shuttle::export_package(r, session.ed);
  REQUIRE_FALSE(mismatch.ok());
  CHECK(mismatch.error().code == "TAPEOUT-SHUTTLE-243");
}

TEST_CASE("a required copy source that is missing stops the export", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  const Scratch s;
  Session session;
  session.cell("user_project_wrapper");
  shuttle::ExportRequest r;
  r.profile = builtin("chipfoundry-caravel");
  r.folder = s / "cf";
  r.ports = shuttle::stub_ports();
  auto exported = shuttle::export_package(r, session.ed);
  REQUIRE_FALSE(exported.ok());
  CHECK(exported.error().code == "TAPEOUT-SHUTTLE-325");
  CHECK_FALSE(fs::exists(s / "cf"));
}

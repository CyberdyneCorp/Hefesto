// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// validate_package, one test per rule, and the wafer.space and IHP exports
// (openspec/changes/m13-tapeout-shuttle tasks.md 8.1, 8.2).
//
// Owner: PACKAGE.

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/shuttle/package/export.hpp"
#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"
#include "hefesto/tapeout/shuttle/package/fs/read.hpp"
#include "hefesto/tapeout/shuttle/ports/scripted_ports.hpp"
#include "hefesto/tapeout/shuttle/package/validate/gds_scan.hpp"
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

/// Raw GDSII records: enough framing for the structural scan.
struct RawGds {
  std::string bytes;

  RawGds& record(std::uint8_t type, std::uint8_t data_type, std::string_view data) {
    const std::size_t length = 4 + data.size() + (data.size() % 2);
    bytes += static_cast<char>(length >> 8U);
    bytes += static_cast<char>(length & 0xFFU);
    bytes += static_cast<char>(type);
    bytes += static_cast<char>(data_type);
    bytes += data;
    if (data.size() % 2 != 0) {
      bytes += '\0';
    }
    return *this;
  }
  RawGds& int2(std::uint8_t type, int value) {
    const std::string data{static_cast<char>((value >> 8) & 0xFF), static_cast<char>(value & 0xFF)};
    return record(type, 0x02, data);
  }
  RawGds& begin(std::string_view name) { return record(0x05, 0x02, std::string(24, '\0')).record(0x06, 0x06, name); }
  RawGds& shape(int layer, int datatype) { return record(0x08, 0, {}).int2(0x0D, layer).int2(0x0E, datatype).record(0x11, 0, {}); }
  RawGds& sref(std::string_view name) { return record(0x0A, 0, {}).record(0x12, 0x06, name).record(0x11, 0, {}); }
  RawGds& end() { return record(0x07, 0, {}); }
  std::string finish() { return record(0x04, 0, {}).bytes; }
};

/// A Tiny Tapeout sky130A folder whose GDS holds tt_um_x with `layer`/`datatype`.
void tt_folder(const fs::path& folder, int layer, int datatype) {
  write_file(folder / "gds/tt_um_x.gds", RawGds{}.begin("tt_um_x").shape(layer, datatype).end().finish());
}

}  // namespace

TEST_CASE("Tiny Tapeout forbidden layers are checked in the written GDS",
          "[cap:tapeout-shuttle-packages][req:Built-in program profiles]") {
  const Scratch s;
  const auto tt = builtin("tinytapeout-sky130A");
  for (const auto& ref : tt.layers.forbidden) {
    INFO(ref.name);
    CHECK(ref.layer.has_value());  // every built-in forbidden layer has its GDS number
  }
  shuttle::ValidateOptions top;
  top.top = "tt_um_x";
  tt_folder(s / "met5", 72, 20);  // met5.drawing
  const auto met5 = codes_of(shuttle::validate_package(tt, s / "met5", top));
  CHECK(met5.contains("TAPEOUT-SHUTTLE-322"));
  CHECK_FALSE(met5.contains("TAPEOUT-SHUTTLE-330"));
  tt_folder(s / "met5pin", 72, 16);  // met5.pin
  CHECK(codes_of(shuttle::validate_package(tt, s / "met5pin", top)).contains("TAPEOUT-SHUTTLE-322"));
  tt_folder(s / "met1", 68, 20);
  CHECK_FALSE(codes_of(shuttle::validate_package(tt, s / "met1", top)).contains("TAPEOUT-SHUTTLE-322"));
  // A layer number with no datatype forbids every datatype of the layer.
  auto any = tt;
  any.layers.forbidden = {shuttle::LayerRef{"met5", 72, std::nullopt}};
  tt_folder(s / "met5fill", 72, 28);
  CHECK(codes_of(shuttle::validate_package(any, s / "met5fill", top)).contains("TAPEOUT-SHUTTLE-322"));
  CHECK_FALSE(codes_of(shuttle::validate_package(any, s / "met1", top)).contains("TAPEOUT-SHUTTLE-322"));
  // A name the validator cannot resolve is reported, not skipped.
  auto named = tt;
  named.layers.forbidden = {shuttle::LayerRef{"met5.drawing", std::nullopt, std::nullopt}};
  const auto report = shuttle::validate_package(named, s / "met5", top);
  CHECK(codes_of(report).contains("TAPEOUT-SHUTTLE-330"));
}

TEST_CASE("the package GDS scan counts references and stops at its table limit",
          "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  RawGds same;
  same.begin("top");
  for (int i = 0; i < 20000; ++i) {
    same.sref("leaf");
  }
  const std::string repeated = same.end().begin("leaf").shape(68, 20).end().finish();
  hefesto::gds::MemorySource repeated_source{
      std::vector<std::byte>(reinterpret_cast<const std::byte*>(repeated.data()),  // NOLINT(*-reinterpret-cast)
                             reinterpret_cast<const std::byte*>(repeated.data()) + repeated.size())};  // NOLINT(*-reinterpret-cast)
  auto scan = shuttle::scan_gds(repeated_source, 4096);  // one name stored once, however often it is used
  REQUIRE(scan.ok());
  CHECK(scan.value().reference_count("leaf") == 20000);
  CHECK(scan.value().tops() == std::vector<std::string>{"top"});
  RawGds distinct;
  distinct.begin("top");
  for (int i = 0; i < 2000; ++i) {
    distinct.sref("cell_" + std::to_string(i));
  }
  const std::string flood = distinct.end().finish();
  hefesto::gds::MemorySource flood_source{
      std::vector<std::byte>(reinterpret_cast<const std::byte*>(flood.data()),  // NOLINT(*-reinterpret-cast)
                             reinterpret_cast<const std::byte*>(flood.data()) + flood.size())};  // NOLINT(*-reinterpret-cast)
  auto limited = shuttle::scan_gds(flood_source, 4096);
  REQUIRE_FALSE(limited.ok());
  CHECK(limited.error().code == "TAPEOUT-SHUTTLE-331");
  CHECK(shuttle::scan_gds(flood).ok());  // within the default 256 MiB
}

TEST_CASE("a gzip package GDS over 1 GiB is refused before it is read",
          "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const Scratch s;
  const fs::path big = s / "gds/tt_um_x.gds.gz";
  fs::create_directories(big.parent_path());
  {
    std::ofstream out(big, std::ios::binary);
    out.write("\x1f\x8b", 2);
    out.seekp(static_cast<std::streamoff>(shuttle::kMaxScanCompressedBytes));  // sparse: no disk is used
    out.put('\0');
  }
  auto scan = shuttle::scan_gds_file(big);
  REQUIRE_FALSE(scan.ok());
  CHECK(scan.error().code == "TAPEOUT-SHUTTLE-331");
  // A plain file is scanned from disk, record by record.
  write_file(s / "plain.gds", RawGds{}.begin("a").shape(1, 0).end().finish());
  auto plain = shuttle::scan_gds_file(s / "plain.gds");
  REQUIRE(plain.ok());
  CHECK(plain.value().all_layers().contains({1, 0}));
}

TEST_CASE("a package GDS larger than the read block is scanned to its end",
          "[cap:tapeout-shuttle-packages][req:Reproduced program prechecks]") {
  // The plain-file scan reads 1 MiB blocks (D15); records straddle the block
  // boundaries and the records after the first block are still seen.
  const Scratch s;
  RawGds gds;
  gds.begin("a");
  for (int i = 0; i < 60000; ++i) {  // 20 bytes each: 1.2 MB
    gds.shape(1, 0);
  }
  gds.shape(7, 3).sref("b").end().begin("b").shape(2, 0).end();
  const std::string bytes = gds.finish();
  REQUIRE(bytes.size() > (std::size_t{1} << 20U));
  write_file(s / "big.gds", bytes);
  auto scan = shuttle::scan_gds_file(s / "big.gds");
  REQUIRE(scan.ok());
  CHECK(scan.value().all_layers() == std::set<std::pair<std::int32_t, std::int32_t>>{{1, 0}, {2, 0}, {7, 3}});
  CHECK(scan.value().reference_count("b") == 1);
  CHECK(scan.value().tops() == std::vector<std::string>{"a"});
  // The whole-file read returns the same bytes.
  const auto read = shuttle::read_whole_file(s / "big.gds");
  REQUIRE(read.has_value());
  CHECK(*read == bytes);
  CHECK_FALSE(shuttle::read_whole_file(s / "absent.gds").has_value());
}

TEST_CASE("a wafer.space export validates; each structural rule is reported","[cap:tapeout-shuttle-packages][req:Reproduced program prechecks]") {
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

TEST_CASE("the sign-off request carries the manifest's hash of the written layout",
          "[cap:tapeout-shuttle-packages][req:Reproduced program prechecks]") {
  // The layout is hashed once, by the package writer (D15 throughput); the
  // sign-off request reuses that hash instead of hashing the bytes again.
  const Scratch s;
  Session session;
  ws_chip(session, true);
  auto request = ws_request(s / "ws");
  request.option = "cob";
  auto scripted = std::make_shared<shuttle::ScriptedSignoffPort>(shuttle::SignoffSummary{});
  request.ports.signoff = scripted;
  REQUIRE(shuttle::export_package(request, session.ed).ok());
  REQUIRE(scripted->last_request().has_value());
  const std::string sha = scripted->last_request()->gds_sha256;
  REQUIRE(sha.size() == 64);
  CHECK(read_file(s / "ws/MANIFEST.sha256").find(sha + "  chip_top.gds") != std::string::npos);
  CHECK(sha == shuttle::sha256_hex(read_file(s / "ws/chip_top.gds")));
}

TEST_CASE("validate_package reports the top, the database unit and a malformed GDS","[cap:tapeout-shuttle-packages][req:Reproduced program prechecks]") {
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

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// rect-csv-io (m13-plugins task 10.3): the reader's refusals and bounds (at and one past each), and the plugin's
// importer and exporter through the in-process fake host. rect-csv-io never reads the magic-compat setting: its
// output is the same in both modes by construction (a native capability), so every bound is checked once per
// mode label below to state that, and the host-level runs of both modes are the golden replay of PLUGIN-IO-01.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "fake_host.hpp"

#include "../../plugins/samples/rect-csv-io/src/rect_csv.hpp"

#include <string>
#include <vector>

extern "C" hf_status hf_plugin_entry_example(const hf_host_api* host, hf_plugin_api* out);

using hefesto::sdk_test::FakeHost;

namespace {

struct Parsed {
  bool ok = false;
  std::string code;
  std::uint64_t line = 0;
  std::vector<rectcsv::Row> rows;
};

// Feeds `text` in chunks of `chunk` bytes (0: all at once).
Parsed parse(std::string_view text, std::size_t chunk = 0) {
  Parsed out;
  rectcsv::Reader reader([&](const rectcsv::Row& row) {
    out.rows.push_back(row);
    return true;
  });
  const std::size_t step = chunk == 0 ? (text.empty() ? 1 : text.size()) : chunk;
  for (std::size_t i = 0; i < text.size() && reader.ok(); i += step) reader.feed(text.substr(i, step));
  reader.finish();
  out.ok = reader.ok();
  out.code = std::string(reader.error().code);
  out.line = reader.error().line;
  return out;
}

std::string rows_csv(std::uint64_t n) {
  std::string text;
  text.reserve(n * 18);
  for (std::uint64_t i = 0; i < n; ++i) text += "m1,0,0,1,1\n";
  return text;
}

const char* mode() { return GENERATE("magic-compat ON", "magic-compat OFF"); }

}  // namespace

TEST_CASE("rect-csv: rows, header, comments, blank lines, CRLF and spaces", "[cap:plugin-sdk][req:Sample plugins]") {
  const std::string text = "Layer,X1,Y1,X2,Y2\r\n# a comment\n\n polysilicon , 0, 0, 10, 10\r\nmetal1,-20,+0,30,10\nm2,1,2,3,4";
  for (std::size_t chunk : {std::size_t{0}, std::size_t{1}, std::size_t{3}, std::size_t{7}}) {
    const Parsed p = parse(text, chunk);
    REQUIRE(p.ok);
    REQUIRE(p.rows.size() == 3);
    CHECK(p.rows[0].layer == "polysilicon");
    CHECK(p.rows[1].x1 == -20);
    CHECK(p.rows[1].y1 == 0);
    CHECK(p.rows[2].layer == "m2");
    CHECK(p.rows[2].y2 == 4);
  }
}

TEST_CASE("rect-csv: the header is only accepted before the first rectangle", "[cap:plugin-sdk][req:Sample plugins]") {
  const Parsed p = parse("m1,0,0,1,1\nlayer,x1,y1,x2,y2\n");
  CHECK_FALSE(p.ok);
  CHECK(p.code == rectcsv::kBadCoordinate);
  CHECK(p.line == 2);
}

TEST_CASE("rect-csv: one refusal per rule, naming the line", "[cap:plugin-sdk][req:Sample plugins]") {
  struct Case {
    const char* text;
    std::string_view code;
  };
  const Case cases[] = {
      {"m1,0,0,1\n", rectcsv::kFieldCount},
      {"m1,0,0,1,1,1\n", rectcsv::kFieldCount},
      {"m1,a,0,1,1\n", rectcsv::kBadCoordinate},
      {"m1,0.5,0,1,1\n", rectcsv::kBadCoordinate},
      {"m1,,0,1,1\n", rectcsv::kBadCoordinate},
      {"m1,99999999999999999999,0,1,1\n", rectcsv::kBadCoordinate},
      {"m1,1,0,1,1\n", rectcsv::kEmptyRectangle},
      {"m1,0,5,1,1\n", rectcsv::kEmptyRectangle},
      {"m1;rm,0,0,1,1\n", rectcsv::kBadLayer},
      {"m1 x,0,0,1,1\n", rectcsv::kBadLayer},
      {"[exit],0,0,1,1\n", rectcsv::kBadLayer},
      {",0,0,1,1\n", rectcsv::kBadLayer},
  };
  for (const Case& c : cases) {
    INFO(c.text);
    const Parsed p = parse(c.text);
    CHECK_FALSE(p.ok);
    CHECK(p.code == c.code);
    CHECK(p.line == 1);
  }
}

TEST_CASE("rect-csv: coordinate bound at and one past +-1000000000", "[cap:plugin-sdk][req:Sample plugins]") {
  INFO(mode());
  CHECK(parse("m1,-1000000000,-1000000000,1000000000,1000000000\n").ok);
  CHECK(parse("m1,-1000000001,0,1,1\n").code == rectcsv::kBadCoordinate);
  CHECK(parse("m1,0,0,1000000001,1\n").code == rectcsv::kBadCoordinate);
}

TEST_CASE("rect-csv: layer name bound at and one past 64 bytes", "[cap:plugin-sdk][req:Sample plugins]") {
  INFO(mode());
  CHECK(parse(std::string(64, 'a') + ",0,0,1,1\n").ok);
  CHECK(parse(std::string(65, 'a') + ",0,0,1,1\n").code == rectcsv::kBadLayer);
}

TEST_CASE("rect-csv: line bound at and one past 4096 bytes (a CR does not count)", "[cap:plugin-sdk][req:Sample plugins]") {
  INFO(mode());
  // A full-length data line: the last field padded with spaces (trimmed).
  const std::string at_data = "m1,0,0,1," + std::string(4096 - 10, ' ') + "1";
  REQUIRE(at_data.size() == 4096);
  CHECK(parse(at_data + "\n").ok);
  CHECK(parse(at_data + "\r\n").ok);
  CHECK(parse(at_data, 0).ok);  // no final LF
  const Parsed past = parse(" " + at_data + "\n", 5);
  CHECK(past.code == rectcsv::kLineTooLong);
  CHECK(past.line == 1);
  CHECK(parse(" " + at_data).code == rectcsv::kLineTooLong);
}

TEST_CASE("rect-csv: row bound at and one past 500000 rectangles", "[cap:plugin-sdk][req:Sample plugins]") {
  INFO(mode());
  const std::string at = rows_csv(rectcsv::kMaxRows);
  const Parsed ok = parse(at, 1 << 16);
  CHECK(ok.ok);
  CHECK(ok.rows.size() == rectcsv::kMaxRows);
  const Parsed past = parse(at + "m1,0,0,1,1\n", 1 << 16);
  CHECK_FALSE(past.ok);
  CHECK(past.code == rectcsv::kTooManyRows);
  CHECK(past.line == rectcsv::kMaxRows + 1);
  CHECK(past.rows.size() == rectcsv::kMaxRows);
  // Comments and blank lines do not count as rows.
  CHECK(parse("# c\n\n" + at, 1 << 16).ok);
}

TEST_CASE("rect-csv-io: the importer paints each row through run_command, in internal units",
          "[cap:plugin-api][req:Importers and exporters][cap:plugin-sdk][req:Sample plugins][PLUGIN-IO-01]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_example) == HF_OK);
  REQUIRE(host.formats.size() == 2);
  CHECK(host.formats[0].id == "example.rect-csv");
  CHECK(host.formats[0].extensions == std::vector<std::string>{".csv"});
  CHECK(host.formats[0].data_kind == HF_DATA_LAYOUT);

  REQUIRE(host.import("example.rect-csv",
                      "layer,x1,y1,x2,y2\npolysilicon,0,0,10,10\nmetal1,20,0,30,10\nmetal2,40,0,50,10\n") == HF_OK);
  CHECK(host.lines == std::vector<std::string>{"box 0i 0i 10i 10i", "paint polysilicon", "box 20i 0i 30i 10i",
                                               "paint metal1", "box 40i 0i 50i 10i", "paint metal2"});
  CHECK(host.diagnostics.empty());
}

TEST_CASE("rect-csv-io: the row cap fits the host's per-callback command budget",
          "[cap:plugin-api][req:Plugin input limits][cap:plugin-sdk][req:Sample plugins]") {
  // Regression: the reader accepted 1 000 000 rows while each row costs two
  // commands, so any file over 500 000 rows failed with the host's HF_E_LIMIT
  // (PLUGIN-CMD-005) instead of importing or naming the sample's own cap.
  INFO(mode());
  constexpr std::uint64_t kHostCommandsPerCallback = 1000000;  // bridge::kMaxCommandsPerCallback
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_example) == HF_OK);
  std::uint64_t commands = 0;
  host.on_run = [&commands](std::string_view) { return ++commands > kHostCommandsPerCallback ? HF_E_LIMIT : HF_OK; };
  const std::string at = rows_csv(500000);
  REQUIRE(host.import("example.rect-csv", at) == HF_OK);
  CHECK(commands == 1000000);
  commands = 0;
  host.lines.clear();
  REQUIRE(host.import("example.rect-csv", at + "m1,0,0,1,1\n") == HF_E_INVALID_ARG);
  REQUIRE_FALSE(host.diagnostics.empty());
  CHECK(host.diagnostics.back().code == "EXAMPLE-CSV-002");
  CHECK(commands == 1000000);
}

TEST_CASE("rect-csv-io: a refused file fails the import with its EXAMPLE-CSV code (the host rolls back)",
          "[cap:plugin-api][req:Importers and exporters][cap:plugin-sdk][req:Sample plugins]") {
  INFO(mode());
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_example) == HF_OK);
  REQUIRE(host.import("example.rect-csv", "m1,0,0,1,1\nm1,x,0,1,1\n") == HF_E_INVALID_ARG);
  REQUIRE(host.diagnostics.size() == 1);
  CHECK(host.diagnostics[0].code == "EXAMPLE-CSV-004");
  CHECK(host.diagnostics[0].text.find("line 2") != std::string::npos);
  CHECK(host.lines.size() == 2);  // the first row was issued; the host's undo group removes it
}

TEST_CASE("rect-csv-io: a failing paint stops the import with the host's status",
          "[cap:plugin-api][req:Importers and exporters]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_example) == HF_OK);
  host.on_run = [](std::string_view line) { return line.rfind("paint", 0) == 0 ? HF_E_PERMISSION : HF_OK; };
  REQUIRE(host.import("example.rect-csv", "m1,0,0,1,1\nm1,0,0,2,2\n") == HF_E_PERMISSION);
  CHECK(host.lines.size() == 2);
}

TEST_CASE("rect-csv-io: an empty file imports nothing", "[cap:plugin-api][req:Importers and exporters]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_example) == HF_OK);
  REQUIRE(host.import("example.rect-csv", "") == HF_OK);
  REQUIRE(host.import("example.rect-csv", "layer,x1,y1,x2,y2\n# only a header\n") == HF_OK);
  CHECK(host.lines.empty());
}

TEST_CASE("rect-csv-io: the exporter writes the header and each layer's paint in technology order",
          "[cap:plugin-api][req:Importers and exporters][cap:plugin-sdk][req:Sample plugins][PLUGIN-IO-01]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_example) == HF_OK);
  host.paint_layers = {{"polysilicon", {hefesto::sdk_test::rect(0, 0, 10, 10)}},
                       {"metal1", {hefesto::sdk_test::rect(20, 0, 30, 10)}},
                       {"metal2", {hefesto::sdk_test::rect(40, 0, 50, 10)}},
                       {"via", {}}};
  REQUIRE(host.export_to("example.rect-csv") == HF_OK);
  CHECK(host.output() == "layer,x1,y1,x2,y2\npolysilicon,0,0,10,10\nmetal1,20,0,30,10\nmetal2,40,0,50,10\n");
}

TEST_CASE("rect-csv-io: export in batches, bound at and one past 500000 rectangles",
          "[cap:plugin-api][req:Importers and exporters][cap:plugin-sdk][req:Sample plugins]") {
  INFO(mode());
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_example) == HF_OK);
  std::vector<hf_rect> many(rectcsv::kMaxRows, hefesto::sdk_test::rect(0, 0, 1, 1));
  host.paint_layers = {{"m1", many}};
  REQUIRE(host.export_to("example.rect-csv") == HF_OK);
  CHECK(host.output().size() == 18 + rectcsv::kMaxRows * 11);
  host.paint_layers[0].second.push_back(hefesto::sdk_test::rect(0, 0, 1, 1));
  REQUIRE(host.export_to("example.rect-csv") == HF_E_LIMIT);
  REQUIRE_FALSE(host.diagnostics.empty());
  CHECK(host.diagnostics.back().code == "EXAMPLE-CSV-002");
}

TEST_CASE("rect-csv-io: a refused write fails the export with the host's status",
          "[cap:plugin-api][req:Import and export commands]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_example) == HF_OK);
  host.paint_layers = {{"m1", {hefesto::sdk_test::rect(0, 0, 1, 1)}}};
  host.output_cap = 10;  // the header alone is 18 bytes
  REQUIRE(host.export_to("example.rect-csv") == HF_E_LIMIT);
}

TEST_CASE("rect-csv-io: an export reads back to the same rows (round trip)", "[cap:plugin-sdk][req:Sample plugins]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_example) == HF_OK);
  host.paint_layers = {{"m1", {hefesto::sdk_test::rect(-5, -5, 5, 5), hefesto::sdk_test::rect(7, 0, 9, 3)}}};
  REQUIRE(host.export_to("example.rect-csv") == HF_OK);
  const Parsed p = parse(host.output());
  REQUIRE(p.ok);
  REQUIRE(p.rows.size() == 2);
  CHECK(p.rows[0].x1 == -5);
  CHECK(p.rows[1].y2 == 3);
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `import` and `export` commands (capability plugin-api, requirements
// "Import and export commands", "Importers and exporters"; Q-PLUGIN-14,
// Q-PLUGIN-15). Owner: IO (m13-plugins task 9.3).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>

#include "bridge/plugin_session.hpp"
#include "hefesto/plugin/io/codes.hpp"
#include "hefesto/plugin/io/streams.hpp"
#include "hefesto/plugin/perm/command_class.hpp"
#include "hefesto/plugin/snapshot/snapshot.hpp"

namespace {

namespace io = hefesto::plugin::io;
namespace bridge = hefesto::plugin::bridge;
namespace snapshot = hefesto::plugin::snapshot;
using hefesto::plugin::test::has_code;
using hefesto::plugin::test::PluginSession;
using hefesto::plugin::test::reply_error;
using hefesto::plugin::test::reply_ok;

io::FormatInfo rect_csv() {
  return io::FormatInfo{"example.rect-csv", "Rectangle CSV", {".csv"}, io::DataKind::layout};
}

/// An exporter writing `text`, then answering `status` (0: HF_OK).
io::ExportFn write_then(std::string text, std::int32_t status) {
  return [text = std::move(text), status](const snapshot::Snapshot&, std::uint32_t, io::HostOStream& out) {
    REQUIRE(out.write(std::as_bytes(std::span{text})).ok());
    return status == 0 ? reply_ok() : reply_error(status);
  };
}

/// An importer painting metal1 at each "x0 y0 x1 y1" line of its input.
io::ImportFn paint_lines(PluginSession& s, bool fail_at_end = false) {
  return [&s, fail_at_end](io::HostIStream& in, hefesto::cmd::CommandContext&) {
    const std::size_t size = in.size();  // LP64: no cast (GCC -Wuseless-cast)
    std::string text(size, '\0');
    REQUIRE(in.read(std::as_writable_bytes(std::span{text})).ok());
    std::size_t start = 0;
    while (start < text.size()) {
      const std::size_t end = std::min(text.find('\n', start), text.size());
      const std::string line = text.substr(start, end - start);
      start = end + 1;
      REQUIRE(bridge::run_command(s.session(), "box values " + line).status == bridge::RunStatus::ok);
      REQUIRE(bridge::run_command(s.session(), "paint metal1").status == bridge::RunStatus::ok);
    }
    return fail_at_end ? reply_error(-2) : reply_ok();
  };
}

}  // namespace

TEST_CASE("Failed export keeps the old file", "[cap:plugin-api][req:Import and export commands]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("top");
  REQUIRE(s.files().write_atomic("/work/top.csv", "old contents\n").ok());
  REQUIRE(s.formats().add_exporter("example", rect_csv(), write_then("0123456789", -2)).ok());
  const auto r = s.run("export -format example.rect-csv /work/top.csv");
  CHECK_FALSE(r.ok());
  CHECK(has_code(r, io::codes::kPluginFailed));
  CHECK(s.files().read("/work/top.csv").value() == "old contents\n");
  CHECK_FALSE(s.files().exists("/work/top.csv.hf-tmp"));
}

TEST_CASE("Successful export replaces the file", "[cap:plugin-api][req:Import and export commands]") {
  PluginSession s;
  s.edit_new("top");
  REQUIRE(s.files().write_atomic("/work/top.csv", "old").ok());
  std::string exported_cell;
  const auto exporter = [&](const snapshot::Snapshot& snap, std::uint32_t cell, io::HostOStream& out) {
    exported_cell = snap.cell(cell)->name;
    const std::string text = "metal1,0,0,10,10\n";
    REQUIRE(out.write(std::as_bytes(std::span{text})).ok());
    return reply_ok();
  };
  REQUIRE(s.formats().add_exporter("example", rect_csv(), exporter).ok());
  s.ok("export -format example.rect-csv /work/top.csv");
  CHECK(exported_cell == "top");
  CHECK(s.files().read("/work/top.csv").value() == "metal1,0,0,10,10\n");
  s.ok("cellname create other");
  s.ok("export -format example.rect-csv -cell other /work/other.csv");
  CHECK(exported_cell == "other");
  CHECK(has_code(s.run("export -format example.rect-csv -cell missing /work/x.csv"), io::codes::kNoCell));
}

TEST_CASE("Built-in format id refused", "[cap:plugin-api][req:Import and export commands]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  REQUIRE(s.files().write_atomic("/work/top.gds", "x").ok());
  const auto r = s.run("import -format gds /work/top.gds");
  REQUIRE_FALSE(r.ok());
  CHECK(has_code(r, io::codes::kUnknownFormat));
  CHECK(r.diagnostics.back().text.find("gds read") != std::string::npos);
  const auto w = s.run("export -format gds /work/top.gds");
  CHECK(w.diagnostics.back().text.find("gds write") != std::string::npos);
}

TEST_CASE("import -list and export -list", "[cap:plugin-api][req:Import and export commands]") {
  PluginSession s;
  CHECK(s.run("import -list").value.to_string().empty());
  REQUIRE(s.formats()
              .add_importer("zeta", io::FormatInfo{"zeta.net", "Zeta netlist", {".zn", ".znet"}, io::DataKind::netlist},
                            paint_lines(s))
              .ok());
  REQUIRE(s.formats().add_importer("example", rect_csv(), paint_lines(s)).ok());
  const auto r = s.run("import -list");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() ==
        "example.rect-csv\tRectangle CSV\t.csv\tlayout\nzeta.net\tZeta netlist\t.zn .znet\tnetlist");
  CHECK(s.run("export -list").value.to_string().empty());
  CHECK(has_code(s.run("import -format"), io::codes::kUsage));
  CHECK(has_code(s.run("import -cell top -format example.rect-csv a.csv"), io::codes::kUsage));
}

TEST_CASE("An import is one undo group, rolled back on failure", "[cap:plugin-api][req:Importers and exporters]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("top");
  REQUIRE(s.files().write_atomic("/work/rects.csv", "0i 0i 10i 10i\n20i 0i 30i 10i\n40i 0i 50i 10i").ok());
  REQUIRE(s.formats().add_importer("example", rect_csv(), paint_lines(s)).ok());
  REQUIRE(s.formats()
              .add_importer("example", io::FormatInfo{"example.bad", "Bad", {".csv"}, io::DataKind::layout},
                            paint_lines(s, true))
              .ok());
  const std::string before = s.paint("top");
  const auto failed = s.run("import -format example.bad /work/rects.csv");
  CHECK(has_code(failed, io::codes::kPluginFailed));
  CHECK(s.paint("top") == before);
  s.ok("import -format example.rect-csv /work/rects.csv");
  CHECK(s.paint("top") == "0 0 10 10;20 0 30 10;40 0 50 10;");
  s.ok("undo");
  CHECK(s.paint("top") == before);  // the three rows undone together
}

TEST_CASE("Import input past the cap is refused before the plugin runs", "[cap:plugin-api][req:Import and export commands]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("top");
  REQUIRE(s.files().write_atomic("/work/rects.csv", "0i 0i 10i 10i").ok());  // 13 bytes
  int calls = 0;
  REQUIRE(s.formats()
              .add_importer("example", rect_csv(),
                            [&calls](io::HostIStream&, hefesto::cmd::CommandContext&) {
                              ++calls;
                              return reply_ok();
                            })
              .ok());
  s.editor().settings.set(hefesto::app::SettingLayer::session, io::kImportMaxBytesSetting, "13");
  s.ok("import -format example.rect-csv /work/rects.csv");  // at the cap
  CHECK(calls == 1);
  s.editor().settings.set(hefesto::app::SettingLayer::session, io::kImportMaxBytesSetting, "12");
  CHECK(has_code(s.run("import -format example.rect-csv /work/rects.csv"), io::codes::kInputTooLarge));
  CHECK(calls == 1);
}

TEST_CASE("Export output past the cap fails and keeps the old file", "[cap:plugin-api][req:Import and export commands]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("top");
  REQUIRE(s.files().write_atomic("/work/top.csv", "old").ok());
  REQUIRE(s.formats()
              .add_exporter("example", rect_csv(),
                            [](const snapshot::Snapshot&, std::uint32_t, io::HostOStream& out) {
                              const std::string text = "0123456789";
                              (void)out.write(std::as_bytes(std::span{text}));
                              return reply_ok();
                            })
              .ok());
  s.editor().settings.set(hefesto::app::SettingLayer::session, io::kExportMaxBytesSetting, "10");
  s.ok("export -format example.rect-csv /work/top.csv");  // exactly at the cap
  CHECK(s.files().read("/work/top.csv").value() == "0123456789");
  REQUIRE(s.files().write_atomic("/work/top.csv", "old").ok());
  s.editor().settings.set(hefesto::app::SettingLayer::session, io::kExportMaxBytesSetting, "9");
  const auto r = s.run("export -format example.rect-csv /work/top.csv");
  CHECK(has_code(r, io::codes::kOutputTooLarge));
  CHECK(s.files().read("/work/top.csv").value() == "old");
  CHECK_FALSE(s.files().exists("/work/top.csv.hf-tmp"));
}

namespace {

/// PERM's class verdict without permissions (every class but denied admitted).
bridge::ClassVerdict by_class(const hefesto::cmd::Invocation& invocation) {
  bridge::ClassVerdict verdict;
  verdict.read = hefesto::plugin::perm::classify(invocation) == hefesto::plugin::perm::CommandClass::read;
  return verdict;
}

}  // namespace

TEST_CASE("An exporter cannot change the design", "[cap:plugin-api][req:Importers and exporters]") {
  // Regression: the exporter ran with no callback scope, so it could run
  // mutate-class commands mid-export with no undo group or rollback.
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("top");
  s.ok("box values 0i 0i 10i 10i; paint metal1");
  const std::string before = s.paint("top");
  bridge::RunStatus read_status = bridge::RunStatus::failed;
  bridge::RunStatus box_status = bridge::RunStatus::ok;
  bridge::RunStatus paint_status = bridge::RunStatus::ok;
  bool refused_code = false;
  const auto exporter = [&](const snapshot::Snapshot&, std::uint32_t, io::HostOStream&) {
    read_status = bridge::run_command(s.session(), "what", by_class).status;
    box_status = bridge::run_command(s.session(), "box values 0i 0i 20i 20i", by_class).status;
    const bridge::RunOutcome paint = bridge::run_command(s.session(), "paint metal2", by_class);
    paint_status = paint.status;
    refused_code = has_code(paint.result, "PLUGIN-SEC-001");
    return reply_ok();
  };
  REQUIRE(s.formats().add_exporter("example", rect_csv(), exporter).ok());
  s.ok("export -format example.rect-csv /work/top.csv");
  CHECK(read_status != bridge::RunStatus::denied);
  CHECK(box_status == bridge::RunStatus::denied);
  CHECK(paint_status == bridge::RunStatus::denied);
  CHECK(refused_code);
  CHECK(s.paint("top") == before);
  CHECK(s.paint("top", "metal2").empty());
  // The read-only scope ends with the exporter.
  CHECK(bridge::run_command(s.session(), "box values 0i 0i 20i 20i", by_class).status == bridge::RunStatus::ok);
}

TEST_CASE("Commands run by an exporter are capped", "[cap:plugin-api][req:Plugin input limits]") {
  // Regression: `export` opened no callback, so take_command() counted
  // nothing and an exporter could run commands without limit.
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("top");
  bridge::RunStatus at_cap = bridge::RunStatus::limit;
  bridge::RunStatus past_cap = bridge::RunStatus::ok;
  const auto exporter = [&](const snapshot::Snapshot&, std::uint32_t, io::HostOStream&) {
    for (std::uint64_t i = 1; i < bridge::kMaxCommandsPerCallback; ++i) {
      REQUIRE(s.session().take_command());
    }
    at_cap = bridge::run_command(s.session(), "what", by_class).status;
    past_cap = bridge::run_command(s.session(), "what", by_class).status;
    return reply_ok();
  };
  REQUIRE(s.formats().add_exporter("example", rect_csv(), exporter).ok());
  s.ok("export -format example.rect-csv /work/top.csv");
  CHECK(at_cap != bridge::RunStatus::limit);
  CHECK(past_cap == bridge::RunStatus::limit);
  CHECK(s.session().commands_taken() == 0);
}

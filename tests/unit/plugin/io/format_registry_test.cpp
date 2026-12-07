// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plugin format registry: descriptors, the desktop's extension query
// and the registration caps (capability plugin-api, requirements
// "Importers and exporters", "Plugin input limits"; Q-PLUGIN-16).
// Owner: IO (m13-plugins tasks 9.2, 9.5).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>

#include "bridge/plugin_session.hpp"
#include "hefesto/plugin/io/codes.hpp"
#include "hefesto/plugin/io/format_registry.hpp"

namespace {

namespace io = hefesto::plugin::io;
using hefesto::plugin::test::reply_ok;

io::FormatInfo format(std::string id, std::vector<std::string> extensions = {".csv"}) {
  return io::FormatInfo{std::move(id), "Some format", std::move(extensions), io::DataKind::layout};
}

io::ExportFn no_export() {
  return [](const hefesto::plugin::snapshot::Snapshot&, std::uint32_t, io::HostOStream&) { return reply_ok(); };
}

io::ImportFn no_import() {
  return [](io::HostIStream&, hefesto::cmd::CommandContext&) { return reply_ok(); };
}

}  // namespace

TEST_CASE("Extension collision", "[cap:plugin-api][req:Importers and exporters]") {
  io::FormatRegistry formats;
  REQUIRE(formats.add_exporter("example", format("example.gds", {".gds"}), no_export()).ok());
  const auto choices = formats.for_extension(".gds", io::Direction::export_);
  REQUIRE(choices.size() == 2);
  CHECK(choices[0].builtin);  // the default for top.gds stays the built-in GDS writer
  CHECK(choices[0].id == "gds");
  CHECK(choices[0].command == "gds write");
  CHECK_FALSE(choices[1].builtin);  // the plugin format, offered when chosen explicitly
  CHECK(choices[1].id == "example.gds");
  CHECK(formats.for_extension(".gds", io::Direction::import).size() == 1);  // no plugin importer
}

TEST_CASE("Format descriptors are validated", "[cap:plugin-api][req:Importers and exporters]") {
  io::FormatRegistry formats;
  for (const char* id : {"other.csv", "example.", "example.Csv", "example", "example.1csv"}) {
    INFO(id);
    const auto r = formats.add_importer("example", format(id), no_import());
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == io::codes::kBadFormat);
  }
  CHECK_FALSE(formats.add_importer("example", format("example.csv", {"csv"}), no_import()).ok());
  CHECK_FALSE(formats.add_importer("example", format("example.csv", {".CSV"}), no_import()).ok());
  io::FormatInfo unnamed = format("example.csv");
  unnamed.display_name.clear();
  CHECK_FALSE(formats.add_importer("example", unnamed, no_import()).ok());
  REQUIRE(formats.add_importer("example", format("example.rect-csv"), no_import()).ok());
  const auto duplicate = formats.add_importer("example", format("example.rect-csv"), no_import());
  REQUIRE_FALSE(duplicate.ok());
  CHECK(duplicate.error().code == io::codes::kDuplicateFormat);
  REQUIRE(formats.add_exporter("example", format("example.rect-csv"), no_export()).ok());  // other direction
  formats.remove("example");
  CHECK(formats.list(io::Direction::import).empty());
  CHECK(formats.list(io::Direction::export_).empty());
}

TEST_CASE("Importers and exporters are capped at 64 per plugin", "[cap:plugin-api][req:Plugin input limits]") {
  // This layer reads no magic-compat setting, so one run covers both modes; the session-level
  // tests run the same caps in each mode.
  io::FormatRegistry formats;
  for (std::size_t i = 0; i < io::kMaxImportersPerPlugin; ++i) {
    REQUIRE(formats.add_importer("example", format("example.f" + std::to_string(i)), no_import()).ok());
    REQUIRE(formats.add_exporter("example", format("example.f" + std::to_string(i)), no_export()).ok());
  }
  const auto importer = formats.add_importer("example", format("example.f64"), no_import());
  REQUIRE_FALSE(importer.ok());
  CHECK(importer.error().code == io::codes::kRegistrationLimit);
  const auto exporter = formats.add_exporter("example", format("example.f64"), no_export());
  REQUIRE_FALSE(exporter.ok());
  CHECK(exporter.error().code == io::codes::kRegistrationLimit);
  CHECK(formats.add_importer("other", format("other.f64"), no_import()).ok());  // per plugin
}

TEST_CASE("Format descriptor strings are capped at 4 KiB", "[cap:plugin-api][req:Plugin input limits]") {
  // This layer reads no magic-compat setting, so one run covers both modes; the session-level
  // tests run the same caps in each mode.
  io::FormatRegistry formats;
  io::FormatInfo info = format("example.csv");
  info.display_name = std::string(io::kMaxDescriptorStringBytes, 'n');
  CHECK(formats.add_importer("example", info, no_import()).ok());
  info.id = "example.tsv";
  info.display_name += 'n';
  const auto past = formats.add_importer("example", info, no_import());
  REQUIRE_FALSE(past.ok());
  CHECK(past.error().code == io::codes::kRegistrationLimit);
  io::FormatInfo many = format("example.many", std::vector<std::string>(io::kMaxExtensionsPerFormat, ".x"));
  CHECK(formats.add_importer("example", many, no_import()).ok());
  many.id = "example.more";
  many.extensions.emplace_back(".y");
  CHECK(formats.add_importer("example", many, no_import()).error().code == io::codes::kBadFormat);  // Q-PLUGIN-36
}

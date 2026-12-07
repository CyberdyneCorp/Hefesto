// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Importers, exporters and their streams through the C ABI (capability
// plugin-api, requirements "Importers and exporters", "Import and export
// commands", "Plugin input limits"). Owner: IO (m13-plugins tasks 9.1-9.3,
// 9.5).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>
#include <thread>
#include <vector>

#include "bridge/abi_fixture.hpp"
#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/io/codes.hpp"
#include "hefesto/plugin/io/format_registry.hpp"
#include "hefesto/plugin/io/streams.hpp"

namespace {

using hefesto::plugin::test::AbiSession;
using hefesto::plugin::test::format;
using hefesto::plugin::test::has_code;
using hefesto::plugin::test::str;
namespace io = hefesto::plugin::io;
namespace abi_codes = hefesto::plugin::codes;

struct Csv {
  const hf_host_api* host = nullptr;
  std::string text;      // what the importer read
  hf_status status = HF_OK;
  hf_status write_status = HF_OK;
};

// Reads its input in 4-byte chunks; paints a square per line "x y".
hf_status import_lines(hf_ctx ctx, void* user, hf_istream in) {
  auto& self = *static_cast<Csv*>(user);
  std::uint64_t size = 0;
  if (self.host->istream_size(ctx, in, &size) != HF_OK) {
    return HF_E_IO;
  }
  char chunk[4];  // NOLINT(cppcoreguidelines-avoid-c-arrays)
  std::uint64_t got = 0;
  do {
    if (self.host->istream_read(ctx, in, chunk, sizeof chunk, &got) != HF_OK) {
      return HF_E_IO;
    }
    self.text.append(chunk, got);
  } while (got > 0);
  if (self.text.size() != size) {
    return HF_E_IO;
  }
  std::size_t start = 0;
  while (start < self.text.size()) {
    const std::size_t end = std::min(self.text.find('\n', start), self.text.size());
    const std::string line = self.text.substr(start, end - start);
    start = end + 1;
    const std::string box = "box values " + line;
    if (self.host->run_command(ctx, str(box), nullptr, nullptr) != HF_OK ||
        self.host->run_command(ctx, str("paint metal1"), nullptr, nullptr) != HF_OK) {
      return HF_E_INTERNAL;
    }
  }
  return self.status;
}

// Writes the exported cell's name, then answers `status`.
hf_status export_name(hf_ctx ctx, void* user, hf_snapshot snapshot, hf_cell cell, hf_ostream out) {
  auto& self = *static_cast<Csv*>(user);
  hf_value info{};
  hf_buffer owner = nullptr;
  if (self.host->snapshot_cell_info(ctx, snapshot, cell, &info, &owner) != HF_OK) {
    return HF_E_INTERNAL;
  }
  const hf_str name = info.items[0].s;
  self.write_status = self.host->ostream_write(ctx, out, name.data, name.len);
  (void)self.host->release(ctx, owner);
  return self.write_status != HF_OK ? self.write_status : self.status;
}

}  // namespace

TEST_CASE("A native importer and exporter through the commands", "[cap:plugin-api][req:Import and export commands]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  s.session.edit_new("top");
  Csv csv{&s.host(), {}, HF_OK, HF_OK};
  const std::vector<hf_str> extensions{str(".csv")};
  hf_importer_desc importer{};
  importer.struct_size = sizeof importer;
  importer.format = format("viafix.rect-csv", extensions);
  importer.run = &import_lines;
  importer.user = &csv;
  hf_exporter_desc exporter{};
  exporter.struct_size = sizeof exporter;
  exporter.format = format("viafix.rect-csv", extensions);
  exporter.run = &export_name;
  exporter.user = &csv;
  REQUIRE(s.in_init([&] { return s.host().register_importer(s.ctx(), &importer); }) == HF_OK);
  REQUIRE(s.in_init([&] { return s.host().register_exporter(s.ctx(), &exporter); }) == HF_OK);
  CHECK(s.session.run("import -list").value.to_string() == "viafix.rect-csv\tRectangle CSV\t.csv\tlayout");

  REQUIRE(s.session.files().write_atomic("/work/r.csv", "0i 0i 10i 10i\n20i 0i 30i 10i").ok());
  s.session.ok("import -format viafix.rect-csv /work/r.csv");
  CHECK(csv.text == "0i 0i 10i 10i\n20i 0i 30i 10i");
  CHECK(s.session.paint("top") == "0 0 10 10;20 0 30 10;");

  s.session.ok("export -format viafix.rect-csv /work/out.txt");
  CHECK(s.session.files().read("/work/out.txt").value() == "top");
  // Failed export keeps the old file.
  csv.status = HF_E_INTERNAL;
  CHECK(has_code(s.session.run("export -format viafix.rect-csv /work/out.txt"), io::codes::kPluginFailed));
  CHECK(s.session.files().read("/work/out.txt").value() == "top");
  CHECK_FALSE(s.session.files().exists("/work/out.txt.hf-tmp"));
  // The output cap answers HF_E_LIMIT to the exporter.
  csv.status = HF_OK;
  s.session.editor().settings.set(hefesto::app::SettingLayer::session, io::kExportMaxBytesSetting, "2");
  CHECK(has_code(s.session.run("export -format viafix.rect-csv /work/out.txt"), io::codes::kOutputTooLarge));
  CHECK(csv.write_status == HF_E_LIMIT);
  CHECK(s.session.files().read("/work/out.txt").value() == "top");
}

TEST_CASE("Streams are command-thread functions", "[cap:plugin-api][req:Threading rules]") {
  AbiSession s;
  std::uint64_t size = 0;
  hf_status status = HF_OK;
  std::thread worker{[&] { status = s.host().istream_size(s.ctx(), nullptr, &size); }};
  worker.join();
  CHECK(status == HF_E_WRONG_THREAD);
  CHECK(s.host().istream_size(s.ctx(), nullptr, &size) == HF_E_INVALID_ARG);
}

TEST_CASE("Native importer and exporter registrations are capped", "[cap:plugin-api][req:Plugin input limits]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  Csv csv{&s.host(), {}, HF_OK, HF_OK};
  const std::vector<hf_str> extensions{str(".csv")};
  std::vector<std::string> ids;
  for (std::size_t i = 0; i <= io::kMaxImportersPerPlugin; ++i) {
    ids.push_back("viafix.f" + std::to_string(i));
  }
  const auto add = [&](const std::string& id, bool importer) {
    if (importer) {
      hf_importer_desc d{};
      d.struct_size = sizeof d;
      d.format = format(id, extensions);
      d.run = &import_lines;
      d.user = &csv;
      return s.in_init([&] { return s.host().register_importer(s.ctx(), &d); });
    }
    hf_exporter_desc d{};
    d.struct_size = sizeof d;
    d.format = format(id, extensions);
    d.run = &export_name;
    d.user = &csv;
    return s.in_init([&] { return s.host().register_exporter(s.ctx(), &d); });
  };
  for (std::size_t i = 0; i < io::kMaxImportersPerPlugin; ++i) {
    REQUIRE(add(ids[i], true) == HF_OK);
    REQUIRE(add(ids[i], false) == HF_OK);
  }
  CHECK(add(ids.back(), true) == HF_E_LIMIT);
  CHECK(add(ids.back(), false) == HF_E_LIMIT);
  CHECK(s.slot.count(abi_codes::kRegLimit) == 2);
}

TEST_CASE("Native format descriptors are checked", "[cap:plugin-api][req:Importers and exporters]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  Csv csv{&s.host(), {}, HF_OK, HF_OK};
  const std::string id_at = "viafix." + std::string(4096 - 7, 'a');
  const std::string id_past = id_at + "a";
  const std::vector<hf_str> extensions{str(".csv")};
  hf_importer_desc d{};
  d.struct_size = sizeof d;
  d.run = &import_lines;
  d.user = &csv;
  d.format = format(id_past, extensions);
  CHECK(s.in_init([&] { return s.host().register_importer(s.ctx(), &d); }) == HF_E_LIMIT);
  d.format = format("other.csv", extensions);  // another plugin's prefix
  CHECK(s.in_init([&] { return s.host().register_importer(s.ctx(), &d); }) == HF_E_INVALID_ARG);
  CHECK(s.slot.count(std::string{io::codes::kBadFormat}) == 1);
  d.format = format("viafix.csv", extensions);
  d.format.data_kind = 7;
  CHECK(s.in_init([&] { return s.host().register_importer(s.ctx(), &d); }) == HF_E_INVALID_ARG);
  d.format.data_kind = HF_DATA_NETLIST;
  d.run = nullptr;
  CHECK(s.in_init([&] { return s.host().register_importer(s.ctx(), &d); }) == HF_E_INVALID_ARG);
  d.run = &import_lines;
  CHECK(s.host().register_importer(s.ctx(), &d) == HF_E_STATE);  // outside init
  CHECK(s.in_init([&] { return s.host().register_importer(s.ctx(), &d); }) == HF_OK);
}

TEST_CASE("Native formats declare at most 32 extensions", "[cap:plugin-api][req:Plugin input limits]") {
  // Q-PLUGIN-36: more than 32 extensions is PLUGIN-IO-050 (it was answered
  // with the registration-limit code PLUGIN-REG-004).
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  Csv csv{&s.host(), {}, HF_OK, HF_OK};
  std::vector<std::string> names;
  for (std::size_t i = 0; i <= io::kMaxExtensionsPerFormat; ++i) {
    names.push_back(".e" + std::to_string(i));
  }
  std::vector<hf_str> extensions;
  for (const auto& n : names) {
    extensions.push_back(str(n));
  }
  const std::vector<hf_str> at(extensions.begin(), extensions.begin() + io::kMaxExtensionsPerFormat);
  hf_importer_desc d{};
  d.struct_size = sizeof d;
  d.run = &import_lines;
  d.user = &csv;
  d.format = hefesto::plugin::test::format("viafix.at", at);
  CHECK(s.in_init([&] { return s.host().register_importer(s.ctx(), &d); }) == HF_OK);
  d.format = hefesto::plugin::test::format("viafix.past", extensions);  // 33
  CHECK(s.in_init([&] { return s.host().register_importer(s.ctx(), &d); }) == HF_E_INVALID_ARG);
  CHECK(s.slot.count(std::string{io::codes::kBadFormat}) == 1);
  CHECK(s.slot.count(abi_codes::kRegLimit) == 0);
}

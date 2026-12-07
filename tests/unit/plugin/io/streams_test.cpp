// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Host byte streams and their caps (capability plugin-api, requirement
// "Import and export commands"; Q-PLUGIN-15). Sizes past the caps are
// virtual: no test allocates gigabytes. Owner: IO (m13-plugins task 9.1).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <cstddef>
#include <string>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/plugin/io/codes.hpp"
#include "hefesto/plugin/io/streams.hpp"

namespace {

namespace io = hefesto::plugin::io;
namespace platform = hefesto::platform;
namespace diag = hefesto::diag;

/// A memory file system whose file sizes can be faked (no bytes stored).
class SizedFileSystem final : public platform::FileSystem {
 public:
  std::uint64_t fake_size = 0;
  diag::Outcome<std::string> read(const platform::Path&) override { return std::string{}; }
  diag::Status write_atomic(const platform::Path&, std::string_view) override { return diag::Done{}; }
  diag::Status append(const platform::Path&, std::string_view) override { return diag::Done{}; }
  bool exists(const platform::Path&) override { return true; }
  diag::Outcome<std::uint64_t> size(const platform::Path&) override { return fake_size; }
  diag::Outcome<std::vector<platform::Path>> list(const platform::Path&) override {
    return std::vector<platform::Path>{};
  }
  diag::Status create_directories(const platform::Path&) override { return diag::Done{}; }
  diag::Status rename(const platform::Path&, const platform::Path&) override { return diag::Done{}; }
  diag::Status remove(const platform::Path&) override { return diag::Done{}; }
};

/// A sink that counts bytes and never reads them.
class CountingSink final : public io::ByteSink {
 public:
  std::uint64_t count = 0;
  diag::Status write(std::span<const std::byte> data) override {
    count += data.size();
    return diag::Done{};
  }
};

std::span<const std::byte> virtual_bytes(std::uint64_t n) {
  // The counting sink never dereferences the data: the span only carries a size.
  static const std::byte one{0};
  const std::size_t size = n;  // LP64: no cast (GCC -Wuseless-cast)
  return {&one, size};
}

}  // namespace

TEST_CASE("Import input is capped by plugins.import.maxBytes", "[cap:plugin-api][req:Import and export commands]") {
  // This layer reads no magic-compat setting, so one run covers both modes; the session-level
  // tests run the same caps in each mode.
  SizedFileSystem files;
  files.fake_size = io::kDefaultImportMaxBytes;  // at the cap: accepted, nothing read
  const auto at = io::FileSource::open(files, "big.csv", io::kDefaultImportMaxBytes);
  REQUIRE(at.ok());
  CHECK(at.value()->size() == io::kDefaultImportMaxBytes);
  files.fake_size = io::kDefaultImportMaxBytes + 1;
  const auto past = io::FileSource::open(files, "big.csv", io::kDefaultImportMaxBytes);
  REQUIRE_FALSE(past.ok());
  CHECK(past.error().code == io::codes::kInputTooLarge);
}

TEST_CASE("Export output is capped by plugins.export.maxBytes", "[cap:plugin-api][req:Import and export commands]") {
  // This layer reads no magic-compat setting, so one run covers both modes; the session-level
  // tests run the same caps in each mode.
  CountingSink sink;
  io::HostOStream out{sink, io::kDefaultExportMaxBytes};
  REQUIRE(out.write(virtual_bytes(io::kDefaultExportMaxBytes - 1)).ok());
  REQUIRE(out.write(virtual_bytes(1)).ok());  // exactly 16 GiB
  CHECK(out.written() == io::kDefaultExportMaxBytes);
  const auto past = out.write(virtual_bytes(1));
  REQUIRE_FALSE(past.ok());
  CHECK(past.error().code == io::codes::kOutputTooLarge);
  CHECK(sink.count == io::kDefaultExportMaxBytes);  // the byte past the cap never reached the sink
  CHECK_FALSE(out.write(virtual_bytes(0)).ok());     // the failure sticks
}

TEST_CASE("Cap settings", "[cap:plugin-api][req:Import and export commands]") {
  hefesto::app::SettingsStack settings;
  CHECK(io::byte_cap(&settings, io::kImportMaxBytesSetting, io::kDefaultImportMaxBytes) == (std::uint64_t{4} << 30));
  CHECK(io::byte_cap(nullptr, io::kExportMaxBytesSetting, io::kDefaultExportMaxBytes) == (std::uint64_t{16} << 30));
  settings.set(hefesto::app::SettingLayer::user, io::kImportMaxBytesSetting, "100");
  CHECK(io::byte_cap(&settings, io::kImportMaxBytesSetting, io::kDefaultImportMaxBytes) == 100);
  for (const char* bad : {"0", "-1", "1GiB", ""}) {
    settings.set(hefesto::app::SettingLayer::user, io::kImportMaxBytesSetting, bad);
    CHECK(io::byte_cap(&settings, io::kImportMaxBytesSetting, io::kDefaultImportMaxBytes) == io::kDefaultImportMaxBytes);
  }
}

TEST_CASE("Input stream reads in chunks and seeks", "[cap:plugin-api][req:Import and export commands]") {
  platform::MemoryFileSystem files;
  REQUIRE(files.write_atomic("in.txt", "0123456789").ok());
  auto source = io::FileSource::open(files, "in.txt", 100);
  REQUIRE(source.ok());
  io::HostIStream in{*source.value()};
  CHECK(in.size() == 10);
  std::array<std::byte, 4> buffer{};
  std::string got;
  for (;;) {
    const auto n = in.read(buffer);
    REQUIRE(n.ok());
    if (n.value() == 0) {
      break;
    }
    got.append(reinterpret_cast<const char*>(buffer.data()), n.value());  // NOLINT
  }
  CHECK(got == "0123456789");
  CHECK(in.seek(8));
  REQUIRE(in.read(buffer).value() == 2);
  CHECK(in.seek(10));
  CHECK_FALSE(in.seek(11));
}

TEST_CASE("Atomic output", "[cap:plugin-api][req:Import and export commands]") {
  platform::MemoryFileSystem files;
  REQUIRE(files.write_atomic("top.csv", "old").ok());
  {
    auto out = io::AtomicOutput::create(files, "top.csv");
    REQUIRE(out.ok());
    const std::string text = "0123456789";
    REQUIRE(out.value()->write(std::as_bytes(std::span{text})).ok());
    CHECK(files.exists("top.csv.hf-tmp"));
    out.value()->abort();
  }
  CHECK(files.read("top.csv").value() == "old");
  CHECK_FALSE(files.exists("top.csv.hf-tmp"));
  {
    auto out = io::AtomicOutput::create(files, "top.csv");
    REQUIRE(out.ok());
    const std::string text = "new";
    REQUIRE(out.value()->write(std::as_bytes(std::span{text})).ok());
    REQUIRE(out.value()->commit().ok());
  }
  CHECK(files.read("top.csv").value() == "new");
  CHECK_FALSE(files.exists("top.csv.hf-tmp"));
  {
    auto out = io::AtomicOutput::create(files, "empty.csv");  // nothing written: an empty file
    REQUIRE(out.ok());
    REQUIRE(out.value()->commit().ok());
  }
  CHECK(files.read("empty.csv").value().empty());
  {
    auto out = io::AtomicOutput::create(files, "dropped.csv");  // destroyed uncommitted: removed
    REQUIRE(out.ok());
  }
  CHECK_FALSE(files.exists("dropped.csv"));
  CHECK_FALSE(files.exists("dropped.csv.hf-tmp"));
}

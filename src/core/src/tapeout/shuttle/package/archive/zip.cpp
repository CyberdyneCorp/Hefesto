// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Deterministic package `.zip` (design D9; Q-TAPEOUT-28).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/archive/zip.hpp"

#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <string_view>
#include <system_error>
#include <vector>

#include "hefesto/tapeout/shuttle/package/codes.hpp"
#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;
namespace fs = std::filesystem;

constexpr std::uint16_t kVersionNeeded = 20;           // 2.0: deflate
constexpr std::uint16_t kVersionMadeBy = (3U << 8U) | 30U;  // Unix, 3.0
constexpr std::uint16_t kMethodDeflate = 8;
constexpr std::uint16_t kFlagUtf8 = 0x0800;
constexpr std::uint16_t kDosTime = 0;                  // 00:00:00
constexpr std::uint16_t kDosDate = (0U << 9U) | (1U << 5U) | 1U;  // 1980-01-01
constexpr std::uint32_t kExternalAttributes = 0100644U << 16U;  // regular file, rw-r--r--
constexpr int kLevel = 6;
constexpr int kRawWindow = -15;
constexpr int kMemoryLevel = 8;

void put16(std::string& out, std::uint32_t v) {
  out.push_back(static_cast<char>(v & 0xFFU));
  out.push_back(static_cast<char>((v >> 8U) & 0xFFU));
}

void put32(std::string& out, std::uint32_t v) {
  put16(out, v & 0xFFFFU);
  put16(out, v >> 16U);
}

std::uint16_t name_flags(std::string_view name) {
  const bool ascii = std::all_of(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
  return ascii ? 0 : kFlagUtf8;
}

diag::Outcome<std::string> deflate_raw(std::string_view data) {
  z_stream zs{};
  if (deflateInit2(&zs, kLevel, Z_DEFLATED, kRawWindow, kMemoryLevel, Z_DEFAULT_STRATEGY) != Z_OK) {
    return diag::make(codes::kZipFailed, "zlib deflateInit2 failed");
  }
  std::string out(deflateBound(&zs, data.size()), '\0');
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast): zlib's C API
  zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
  zs.avail_in = static_cast<uInt>(data.size());
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): zlib's C API
  zs.next_out = reinterpret_cast<Bytef*>(out.data());
  zs.avail_out = static_cast<uInt>(out.size());
  const int status = deflate(&zs, Z_FINISH);
  out.resize(zs.total_out);
  deflateEnd(&zs);
  if (status != Z_STREAM_END) {
    return diag::make(codes::kZipFailed, "zlib deflate failed");
  }
  return out;
}

std::uint32_t crc_of(std::string_view data) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): zlib's C API
  const auto* bytes = reinterpret_cast<const Bytef*>(data.data());
  return static_cast<std::uint32_t>(crc32(crc32(0L, Z_NULL, 0), bytes, static_cast<uInt>(data.size())));
}

struct Record {
  std::string_view name;
  std::uint32_t crc = 0;
  std::uint32_t compressed = 0;
  std::uint32_t size = 0;
  std::uint32_t offset = 0;
};

/// The fields shared by the local header and the central directory entry.
void put_common(std::string& out, const Record& r) {
  put16(out, kVersionNeeded);
  put16(out, name_flags(r.name));
  put16(out, kMethodDeflate);
  put16(out, kDosTime);
  put16(out, kDosDate);
  put32(out, r.crc);
  put32(out, r.compressed);
  put32(out, r.size);
  put16(out, static_cast<std::uint32_t>(r.name.size()));
  put16(out, 0);  // extra field length
}

void put_central(std::string& out, const Record& r) {
  put32(out, 0x02014b50U);
  put16(out, kVersionMadeBy);
  put_common(out, r);
  put16(out, 0);  // comment length
  put16(out, 0);  // disk number
  put16(out, 0);  // internal attributes
  put32(out, kExternalAttributes);
  put32(out, r.offset);
  out.append(r.name);
}

diag::Diagnostic size_error(const ZipLimits& limits) {
  return diag::make(codes::kZipSize, "the .zip would be larger than " + std::to_string(limits.max_bytes) + " bytes");
}

diag::Status check_entries(std::span<const ZipEntry> entries, const ZipLimits& limits) {
  if (entries.size() > limits.max_entries) {
    return diag::make(codes::kZipEntries, "the .zip would hold " + std::to_string(entries.size()) +
                                              " entries, more than " + std::to_string(limits.max_entries));
  }
  std::set<std::string_view> paths;
  for (const ZipEntry& e : entries) {
    if (e.bytes.size() >= limits.max_bytes || e.path.size() > 0xFFFFU) {
      return size_error(limits);
    }
    if (!paths.insert(e.path).second) {
      return diag::make(codes::kZipFailed, "the .zip would hold \"" + e.path + "\" twice");
    }
  }
  return diag::Done{};
}

diag::Outcome<std::string> read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return diag::make(codes::kZipFailed, "cannot read " + path.string());
  }
  return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace

diag::Outcome<std::string> build_zip(std::span<const ZipEntry> input, const ZipLimits& limits) {
  if (auto checked = check_entries(input, limits); !checked) {
    return checked.error();
  }
  std::vector<const ZipEntry*> entries;
  for (const ZipEntry& e : input) {
    entries.push_back(&e);
  }
  std::sort(entries.begin(), entries.end(), [](const ZipEntry* a, const ZipEntry* b) { return a->path < b->path; });
  std::string out;
  std::vector<Record> records;
  for (const ZipEntry* e : entries) {
    auto compressed = deflate_raw(e->bytes);
    if (!compressed) {
      return compressed.error();
    }
    Record r{e->path, crc_of(e->bytes), static_cast<std::uint32_t>(compressed.value().size()),
             static_cast<std::uint32_t>(e->bytes.size()), static_cast<std::uint32_t>(out.size())};
    if (out.size() + 30 + e->path.size() + compressed.value().size() >= limits.max_bytes) {
      return size_error(limits);
    }
    put32(out, 0x04034b50U);
    put_common(out, r);
    out.append(e->path);
    out.append(compressed.value());
    records.push_back(r);
  }
  const auto directory_offset = static_cast<std::uint32_t>(out.size());
  for (const Record& r : records) {
    put_central(out, r);
  }
  if (out.size() + 22 >= limits.max_bytes) {
    return size_error(limits);
  }
  const auto directory_size = static_cast<std::uint32_t>(out.size() - directory_offset);
  put32(out, 0x06054b50U);
  put16(out, 0);
  put16(out, 0);
  put16(out, static_cast<std::uint32_t>(records.size()));
  put16(out, static_cast<std::uint32_t>(records.size()));
  put32(out, directory_size);
  put32(out, directory_offset);
  put16(out, 0);  // comment length
  return out;
}

diag::Outcome<diag::Done> write_zip(const fs::path& folder, std::span<const std::string> paths,
                                    const fs::path& zip_path, const ZipLimits& limits) {
  if (paths.size() > limits.max_entries) {
    return diag::make(codes::kZipEntries, "the .zip would hold " + std::to_string(paths.size()) +
                                              " entries, more than " + std::to_string(limits.max_entries));
  }
  std::vector<ZipEntry> entries;
  entries.reserve(paths.size());
  for (const std::string& path : paths) {
    auto bytes = read_file(folder / path);
    if (!bytes) {
      return bytes.error();
    }
    entries.push_back(ZipEntry{path, std::move(bytes).value()});
  }
  auto archive = build_zip(entries, limits);
  if (!archive) {
    return archive.error();
  }
  fs::path temporary = zip_path;
  temporary += std::string{kTemporarySuffix};
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out.write(archive.value().data(), static_cast<std::streamsize>(archive.value().size()));
    if (!out) {
      std::error_code ec;
      fs::remove(temporary, ec);
      return diag::make(codes::kZipFailed, "cannot write " + zip_path.string());
    }
  }
  std::error_code ec;
  fs::rename(temporary, zip_path, ec);
  if (ec) {
    fs::remove(temporary, ec);
    return diag::make(codes::kZipFailed, "cannot write " + zip_path.string() + ": " + ec.message());
  }
  return diag::Done{};
}

}  // namespace hefesto::tapeout::shuttle

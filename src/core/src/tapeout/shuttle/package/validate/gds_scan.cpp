// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Bounded structural GDS scan (design D8).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/validate/gds_scan.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <system_error>
#include <vector>

#include "hefesto/gds/stream/gzip.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/tapeout/shuttle/package/codes.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace codes = package_codes;

constexpr std::uint8_t kUnits = 0x03;
constexpr std::uint8_t kEndLib = 0x04;
constexpr std::uint8_t kBgnStr = 0x05;
constexpr std::uint8_t kStrName = 0x06;
constexpr std::uint8_t kEndStr = 0x07;
constexpr std::uint8_t kLayer = 0x0D;
constexpr std::uint8_t kDatatype = 0x0E;
constexpr std::uint8_t kSname = 0x12;
constexpr std::uint8_t kTextType = 0x16;
constexpr std::uint8_t kBoxType = 0x2E;
constexpr std::uint8_t kEndEl = 0x11;
// What one table entry costs beyond its name (node and bookkeeping).
constexpr std::uint64_t kEntryCost = 64;

diag::Diagnostic malformed(std::size_t offset, std::string_view why) {
  return diag::make(codes::kLayoutUnreadable,
                    "the package GDS is malformed at byte " + std::to_string(offset) + ": " + std::string{why});
}

std::uint32_t byte_at(std::string_view data, std::size_t i) {
  return static_cast<unsigned char>(data[i]);
}

std::int32_t i2(std::string_view data) {
  return static_cast<std::int16_t>((byte_at(data, 0) << 8U) | byte_at(data, 1));
}

/// A GDSII eight-byte real (excess-64 base-16 exponent).
double real8(std::string_view data) {
  const std::uint32_t head = byte_at(data, 0);
  const int exponent = static_cast<int>(head & 0x7FU) - 64;
  double mantissa = 0.0;
  for (std::size_t i = 1; i < 8; ++i) {
    mantissa = mantissa * 256.0 + static_cast<double>(byte_at(data, i));
  }
  mantissa /= std::pow(2.0, 56);
  const double value = mantissa * std::pow(16.0, exponent);
  return (head & 0x80U) != 0 ? -value : value;
}

std::string text_of(std::string_view data) {
  std::string s{data};
  while (!s.empty() && s.back() == '\0') {
    s.pop_back();
  }
  return s;
}

/// The per-element state: the layer of the current element.
struct ScanState {
  GdsScan scan;
  GdsStructure* current = nullptr;
  std::optional<std::int32_t> layer;
  bool ended = false;
  std::uint64_t table_bytes = 0;  // the estimated size of scan's structure table
  std::uint64_t max_table_bytes = kMaxScanTableBytes;
};

diag::Status charge(ScanState& s, std::uint64_t bytes, std::size_t offset) {
  s.table_bytes += bytes;
  if (s.table_bytes > s.max_table_bytes) {
    return diag::make(codes::kScanLimit, "the package GDS structure table needs more than " +
                                             std::to_string(s.max_table_bytes >> 20U) + " MiB at byte " +
                                             std::to_string(offset) + "; the scan stops");
  }
  return diag::Done{};
}

diag::Status add_reference(ScanState& s, std::string name, std::size_t offset) {
  const auto [it, added] = s.current->references.try_emplace(std::move(name), 0);
  ++it->second;
  return added ? charge(s, kEntryCost + it->first.size(), offset) : diag::Status{diag::Done{}};
}

diag::Status add_layer(ScanState& s, std::int32_t datatype, std::size_t offset) {
  const bool added = s.current->layers.emplace(s.layer.value_or(0), datatype).second;
  return added ? charge(s, kEntryCost, offset) : diag::Status{diag::Done{}};
}

diag::Status apply(ScanState& s, std::uint8_t type, std::string_view data, std::size_t offset) {
  const bool needs_structure = type == kStrName || type == kSname || type == kLayer || type == kDatatype ||
                               type == kTextType || type == kBoxType;
  if (needs_structure && s.current == nullptr) {
    return malformed(offset, "element record outside a structure");
  }
  if ((type == kLayer || type == kDatatype || type == kTextType || type == kBoxType) && data.size() < 2) {
    return malformed(offset, "short record");
  }
  switch (type) {
    case kUnits:
      if (data.size() < 16) {
        return malformed(offset, "short UNITS record");
      }
      s.scan.database_unit_m = real8(data.substr(8, 8));
      break;
    case kBgnStr:
      s.scan.structures.emplace_back();
      s.current = &s.scan.structures.back();
      return charge(s, sizeof(GdsStructure) + kEntryCost, offset);
    case kStrName:
      s.current->name = text_of(data);
      return charge(s, s.current->name.size(), offset);
    case kEndStr:
      s.current = nullptr;
      break;
    case kSname:
      return add_reference(s, text_of(data), offset);
    case kLayer:
      s.layer = i2(data);
      break;
    case kDatatype:
    case kTextType:
    case kBoxType:
      return add_layer(s, i2(data), offset);
    case kEndEl:
      s.layer.reset();
      break;
    case kEndLib:
      s.ended = true;
      break;
    default:
      break;
  }
  return diag::Done{};
}

/// Whole records out of a byte source read in large blocks: one virtual read
/// per block instead of two per record, and each record parsed where it lies
/// in the block (D15: the per-record reads cost more than the scan itself).
class RecordReader {
 public:
  explicit RecordReader(gds::ByteSource& source) : source_(&source), buffer_(kBlock) {}

  /// The next record, header included; empty at the end of the stream (a
  /// partial header is no record).
  diag::Outcome<std::string_view> next(std::uint64_t at) {
    if (available() < 4) {
      if (auto filled = fill(4); !filled) {
        return filled.error();
      }
      if (available() < 4) {
        return std::string_view{};
      }
    }
    const std::size_t length = (byte_at(view(), 0) << 8U) | byte_at(view(), 1);
    if (length < 4) {
      return malformed(at, "bad record length");
    }
    if (available() < length) {
      if (auto filled = fill(length); !filled) {
        return filled.error();
      }
      if (available() < length) {
        return malformed(at, "bad record length");
      }
    }
    const std::string_view record = view().substr(0, length);
    next_ += length;
    return record;
  }

 private:
  static constexpr std::size_t kBlock = std::size_t{1} << 20U;

  [[nodiscard]] std::size_t available() const { return filled_ - next_; }

  [[nodiscard]] std::string_view view() const {
    return {buffer_.data() + next_, available()};  // NOLINT(*-pointer-arithmetic)
  }

  /// Reads until `bytes` bytes (one record at most, never more than the
  /// block) are available from next_ or the stream ends.
  diag::Status fill(std::size_t bytes) {
    std::memmove(buffer_.data(), buffer_.data() + next_, available());  // NOLINT(*-pointer-arithmetic)
    filled_ -= next_;
    next_ = 0;
    while (filled_ < bytes) {
      auto n = source_->read(std::as_writable_bytes(std::span{buffer_}.subspan(filled_)));
      if (!n) {
        return diag::make(codes::kLayoutUnreadable, "the package GDS cannot be inflated: " + n.error().text);
      }
      if (n.value() == 0) {
        break;
      }
      filled_ += n.value();
    }
    return diag::Done{};
  }

  gds::ByteSource* source_;
  std::vector<char> buffer_;
  std::size_t next_ = 0;
  std::size_t filled_ = 0;
};

/// A plain GDS file read from disk in the blocks the record reader asks for.
class FileSource final : public gds::ByteSource {
 public:
  explicit FileSource(std::ifstream& in) : in_(&in) {}

  diag::Outcome<std::size_t> read(std::span<std::byte> out) override {
    in_->read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));  // NOLINT(*-reinterpret-cast)
    const auto got = static_cast<std::size_t>(in_->gcount());
    if (got < out.size() && in_->bad()) {
      return diag::make(codes::kLayoutUnreadable, "the package GDS cannot be read");
    }
    position_ += got;
    return got;
  }
  [[nodiscard]] std::uint64_t position() const noexcept override { return position_; }
  diag::Status seek(std::uint64_t offset) override {
    in_->clear();
    in_->seekg(static_cast<std::streamoff>(offset));
    position_ = offset;
    return diag::Done{};
  }

 private:
  std::ifstream* in_;
  std::uint64_t position_ = 0;
};

/// `data`, a GDS stream or its gzip form, scanned as it is inflated.
diag::Outcome<GdsScan> scan_source(std::vector<std::byte> data) {
  if (gds::is_gzip(data)) {
    const std::unique_ptr<gds::ByteSource> source =
        gds::make_gzip_source(std::move(data), gds::kMaxGzipFeed, kMaxScanInflatedBytes);
    return scan_gds(*source);
  }
  gds::MemorySource source{std::move(data)};
  return scan_gds(source);
}

}  // namespace

std::vector<std::string> GdsScan::tops() const {
  std::set<std::string> referenced;
  for (const GdsStructure& s : structures) {
    for (const auto& [name, count] : s.references) {
      referenced.insert(name);
    }
  }
  std::vector<std::string> out;
  for (const GdsStructure& s : structures) {
    if (!referenced.contains(s.name)) {
      out.push_back(s.name);
    }
  }
  return out;
}

std::size_t GdsScan::reference_count(std::string_view name) const {
  std::size_t count = 0;
  for (const GdsStructure& s : structures) {
    if (const auto it = s.references.find(name); it != s.references.end()) {
      count += it->second;
    }
  }
  return count;
}

std::set<std::pair<std::int32_t, std::int32_t>> GdsScan::all_layers() const {
  std::set<std::pair<std::int32_t, std::int32_t>> out;
  for (const GdsStructure& s : structures) {
    out.insert(s.layers.begin(), s.layers.end());
  }
  return out;
}

diag::Outcome<GdsScan> scan_gds(gds::ByteSource& source, std::uint64_t max_table_bytes) {
  ScanState state;
  state.max_table_bytes = max_table_bytes;
  RecordReader reader{source};
  std::uint64_t at = 0;
  while (!state.ended) {
    auto record = reader.next(at);
    if (!record) {
      return record.error();
    }
    if (record.value().empty()) {
      break;  // end of stream
    }
    const std::string_view r = record.value();
    if (auto applied = apply(state, static_cast<std::uint8_t>(r[2]), r.substr(4), at); !applied) {
      return applied.error();
    }
    at += r.size();
  }
  if (!state.ended) {
    return malformed(at, "no ENDLIB record");
  }
  return std::move(state.scan);
}

diag::Outcome<GdsScan> scan_gds(std::string bytes) {
  std::vector<std::byte> data(bytes.size());
  std::memcpy(data.data(), bytes.data(), bytes.size());
  bytes = std::string{};
  return scan_source(std::move(data));
}

diag::Outcome<GdsScan> scan_gds_file(const std::filesystem::path& path) {
  std::error_code ec;
  const std::uint64_t size = std::filesystem::file_size(path, ec);
  std::ifstream in(path, std::ios::binary);
  if (ec || !in) {
    return diag::make(codes::kLayoutUnreadable, "the package GDS " + path.filename().string() + " cannot be read");
  }
  std::array<char, 2> magic{};
  in.read(magic.data(), magic.size());
  const bool gzip = in.gcount() == 2 && static_cast<unsigned char>(magic[0]) == 0x1F &&
                    static_cast<unsigned char>(magic[1]) == 0x8B;
  if (size > (gzip ? kMaxScanCompressedBytes : kMaxScanFileBytes)) {
    return diag::make(codes::kScanLimit, "the package GDS " + path.filename().string() + " is larger than " +
                                             std::to_string((gzip ? kMaxScanCompressedBytes : kMaxScanFileBytes) >> 20U) +
                                             " MiB" + (gzip ? " compressed" : "") + "; it is not scanned");
  }
  in.clear();
  in.seekg(0);
  if (!gzip) {
    FileSource source{in};
    return scan_gds(source);
  }
  std::vector<std::byte> data(static_cast<std::size_t>(size));
  in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size));  // NOLINT(*-reinterpret-cast)
  if (static_cast<std::uint64_t>(in.gcount()) != size) {
    return diag::make(codes::kLayoutUnreadable, "the package GDS " + path.filename().string() + " cannot be read");
  }
  return scan_source(std::move(data));
}

}  // namespace hefesto::tapeout::shuttle

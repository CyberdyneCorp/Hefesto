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
constexpr std::size_t kRecordMax = 0xFFFF;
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

/// Reads until `out` is full or the stream ends; the count read.
diag::Outcome<std::size_t> read_exact(gds::ByteSource& source, std::span<std::byte> out) {
  std::size_t done = 0;
  while (done < out.size()) {
    auto n = source.read(out.subspan(done));
    if (!n) {
      return diag::make(codes::kLayoutUnreadable, "the package GDS cannot be inflated: " + n.error().text);
    }
    if (n.value() == 0) {
      break;
    }
    done += n.value();
  }
  return done;
}

/// A plain GDS file read from disk in 1 MiB blocks as it is scanned: the scan asks for every record's
/// header and body separately, and two stream reads per record cost more
/// than the scan itself (D15, perf run 50279194556).
class StreamSource final : public gds::ByteSource {
 public:
  explicit StreamSource(std::ifstream& in) : in_(&in), buffer_(kBlock) {}

  diag::Outcome<std::size_t> read(std::span<std::byte> out) override {
    std::size_t done = 0;
    while (done < out.size()) {
      if (next_ == filled_) {
        auto refilled = refill();
        if (!refilled) {
          return refilled.error();
        }
        if (filled_ == 0) {
          break;
        }
      }
      const std::size_t take = std::min(out.size() - done, filled_ - next_);
      std::memcpy(out.data() + done, buffer_.data() + next_, take);
      next_ += take;
      done += take;
    }
    position_ += done;
    return done;
  }
  [[nodiscard]] std::uint64_t position() const noexcept override { return position_; }
  diag::Status seek(std::uint64_t offset) override {
    in_->clear();
    in_->seekg(static_cast<std::streamoff>(offset));
    position_ = offset;
    next_ = filled_ = 0;
    return diag::Done{};
  }

 private:
  static constexpr std::size_t kBlock = std::size_t{1} << 20U;

  diag::Status refill() {
    in_->read(reinterpret_cast<char*>(buffer_.data()), static_cast<std::streamsize>(buffer_.size()));  // NOLINT(*-reinterpret-cast)
    filled_ = static_cast<std::size_t>(in_->gcount());
    next_ = 0;
    if (filled_ < buffer_.size() && in_->bad()) {
      return diag::make(codes::kLayoutUnreadable, "the package GDS cannot be read");
    }
    return diag::Done{};
  }

  std::ifstream* in_;
  std::vector<std::byte> buffer_;
  std::size_t next_ = 0;
  std::size_t filled_ = 0;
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
  std::array<std::byte, kRecordMax> record{};
  std::uint64_t at = 0;
  while (!state.ended) {
    auto head = read_exact(source, std::span{record}.first(4));
    if (!head) {
      return head.error();
    }
    if (head.value() < 4) {
      break;  // end of stream (a partial header is no record)
    }
    const std::size_t length = (static_cast<std::size_t>(record[0]) << 8U) | static_cast<std::size_t>(record[1]);
    const auto type = static_cast<std::uint8_t>(record[2]);
    if (length < 4) {
      return malformed(at, "bad record length");
    }
    auto body = read_exact(source, std::span{record}.subspan(4, length - 4));
    if (!body) {
      return body.error();
    }
    if (body.value() < length - 4) {
      return malformed(at, "bad record length");
    }
    const std::string_view data{reinterpret_cast<const char*>(record.data()) + 4, length - 4};  // NOLINT(*-reinterpret-cast)
    if (auto applied = apply(state, type, data, at); !applied) {
      return applied.error();
    }
    at += length;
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
    StreamSource source{in};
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

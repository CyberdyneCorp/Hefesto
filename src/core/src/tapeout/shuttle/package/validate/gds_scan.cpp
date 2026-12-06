// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Bounded structural GDS scan (design D8).
//
// Owner: PACKAGE.

#include "hefesto/tapeout/shuttle/package/validate/gds_scan.hpp"

#include <cmath>
#include <optional>

#include "hefesto/cell/mag_io.hpp"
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
constexpr std::uint64_t kMaxInflated = std::uint64_t{4} << 30;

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
};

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
      break;
    case kStrName:
      s.current->name = text_of(data);
      break;
    case kEndStr:
      s.current = nullptr;
      break;
    case kSname:
      s.current->references.push_back(text_of(data));
      break;
    case kLayer:
      s.layer = i2(data);
      break;
    case kDatatype:
    case kTextType:
    case kBoxType:
      s.current->layers.emplace(s.layer.value_or(0), i2(data));
      break;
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

}  // namespace

std::vector<std::string> GdsScan::tops() const {
  std::set<std::string> referenced;
  for (const GdsStructure& s : structures) {
    referenced.insert(s.references.begin(), s.references.end());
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
    for (const std::string& r : s.references) {
      count += r == name ? 1U : 0U;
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

diag::Outcome<GdsScan> scan_gds(std::string bytes) {
  auto inflated = cell::maybe_decompress(std::move(bytes), kMaxInflated);
  if (!inflated) {
    return diag::make(codes::kLayoutUnreadable, "the package GDS cannot be inflated: " + inflated.error().text);
  }
  const std::string_view data = inflated.value();
  ScanState state;
  std::size_t at = 0;
  while (at + 4 <= data.size() && !state.ended) {
    const std::size_t length = (byte_at(data, at) << 8U) | byte_at(data, at + 1);
    if (length < 4 || at + length > data.size()) {
      return malformed(at, "bad record length");
    }
    if (auto applied = apply(state, static_cast<std::uint8_t>(byte_at(data, at + 2)), data.substr(at + 4, length - 4), at);
        !applied) {
      return applied.error();
    }
    at += length;
  }
  if (!state.ended) {
    return malformed(at, "no ENDLIB record");
  }
  return std::move(state.scan);
}

}  // namespace hefesto::tapeout::shuttle

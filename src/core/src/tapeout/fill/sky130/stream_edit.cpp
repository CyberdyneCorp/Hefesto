// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Edits of the in-memory tile streams of the sky130 tiled fill (design D6;
// tasks.md 5.2, 5.3, 7.3): the x/28 remap (Q-TAPEOUT-9), the elements an
// obstruction of every layer removes (spec "Fill blockage and protected
// regions"), and the structure spans the read-only tile abstracts of
// apply() point at.
//
// Owner: SKYFILL.

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/tapeout/fill/sky130/tiled.hpp"
#include "tapeout/fill/sky130/gds_records.hpp"

namespace hefesto::tapeout::fill {

namespace {

using namespace sky130_detail;

// A GDS 8-byte real: sign, excess-64 base-16 exponent, 56-bit fraction.
double real8(std::string_view s, std::size_t at) {
  const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(s[at + i]); };
  std::uint64_t fraction = 0;
  for (std::size_t i = 1; i < 8; ++i) {
    fraction = (fraction << 8U) | byte(i);
  }
  const int exponent = static_cast<int>(byte(0) & 0x7FU) - 64;
  double value = static_cast<double>(fraction) / 72057594037927936.0;  // 2^56
  for (int e = 0; e < exponent; ++e) {
    value *= 16.0;
  }
  for (int e = 0; e > exponent; --e) {
    value /= 16.0;
  }
  return (byte(0) & 0x80U) != 0 ? -value : value;
}

std::int32_t int4(std::string_view s, std::size_t at) {
  const auto b = [&](std::size_t i) { return static_cast<std::uint32_t>(static_cast<unsigned char>(s[at + i])); };
  return static_cast<std::int32_t>((b(0) << 24U) | (b(1) << 16U) | (b(2) << 8U) | b(3));
}

// The bounding box of an XY record's points, in database units.
db::Rect xy_bounds(std::string_view s, std::size_t at, std::size_t length) {
  db::Rect r{0, 0, 0, 0};
  bool first = true;
  for (std::size_t p = at + kRecordHeader; p + 8 <= at + length; p += 8) {
    const db::Coord x = int4(s, p);
    const db::Coord y = int4(s, p + 4);
    r = first ? db::Rect{x, y, x, y}
              : db::Rect{std::min(r.x0, x), std::min(r.y0, y), std::max(r.x1, x), std::max(r.y1, y)};
    first = false;
  }
  return r;
}

bool overlaps_any(const db::Rect& r, double nm_per_db, const std::vector<db::Rect>& rects_nm) {
  const double x0 = r.x0 * nm_per_db;
  const double y0 = r.y0 * nm_per_db;
  const double x1 = r.x1 * nm_per_db;
  const double y1 = r.y1 * nm_per_db;
  return std::any_of(rects_nm.begin(), rects_nm.end(), [&](const db::Rect& o) {
    return x0 < o.x1 && o.x0 < x1 && y0 < o.y1 && o.y0 < y1;
  });
}

std::string strip_nuls(std::string_view payload) { return std::string{payload.substr(0, payload.find('\0'))}; }

// The copy of a stream with the obstructed elements left out.
class ElementFilter {
 public:
  ElementFilter(std::string_view stream, const std::vector<db::Rect>& rects_nm) : s_(stream), rects_(rects_nm) {
    out_.reserve(stream.size());
  }

  void visit(unsigned char type, std::size_t at, std::size_t length) {
    if (type == record::kUnits && length >= kRecordHeader + 16) {
      nm_per_db_ = real8(s_, at + kRecordHeader + 8) * 1e9;
    } else if (type == record::kBoundary || type == record::kPath || type == record::kBox) {
      out_.append(s_.substr(copied_, at - copied_));
      copied_ = at;
      open_ = true;
      drop_ = false;
    } else if (type == record::kXy && open_) {
      drop_ = overlaps_any(xy_bounds(s_, at, length), nm_per_db_, rects_);
    } else if (type == record::kEndEl && open_) {
      if (drop_) {
        ++dropped_;
      } else {
        out_.append(s_.substr(copied_, at + length - copied_));
      }
      copied_ = at + length;
      open_ = false;
    }
  }

  std::string finish() {
    out_.append(s_.substr(copied_));
    return std::move(out_);
  }
  [[nodiscard]] std::uint64_t dropped() const noexcept { return dropped_; }

 private:
  std::string_view s_;
  const std::vector<db::Rect>& rects_;
  std::string out_;
  double nm_per_db_ = 1.0;
  std::size_t copied_ = 0;
  bool open_ = false;
  bool drop_ = false;
  std::uint64_t dropped_ = 0;
};

}  // namespace

std::uint64_t remap_gds_layers(std::string& stream, const std::vector<GdsRemap>& table) {
  std::map<std::pair<int, int>, GdsPair> map;
  for (const GdsRemap& row : table) {
    map.emplace(std::pair{row.from.layer, row.from.datatype}, row.to);
  }
  std::uint64_t remapped = 0;
  std::optional<std::size_t> layer_at;  // payload offset of the element's LAYER
  each_record(stream, [&](unsigned char type, std::size_t at, std::size_t length) {
    const bool short_value = length < kRecordHeader + 2;
    if (type == record::kLayer && !short_value) {
      layer_at = at + kRecordHeader;
      return;
    }
    if (type == record::kDataType && !short_value && layer_at) {
      const auto found = map.find({get16(stream, *layer_at), get16(stream, at + kRecordHeader)});
      if (found != map.end()) {
        put16(stream, *layer_at, found->second.layer);
        put16(stream, at + kRecordHeader, found->second.datatype);
        ++remapped;
      }
    }
    if (type == record::kDataType || type == record::kEndEl) {
      layer_at.reset();
    }
  });
  return remapped;
}

std::uint64_t drop_obstructed(std::string& stream, const std::vector<db::Rect>& rects_nm) {
  if (rects_nm.empty()) {
    return 0;
  }
  ElementFilter filter(stream, rects_nm);
  each_record(stream, [&](unsigned char type, std::size_t at, std::size_t length) { filter.visit(type, at, length); });
  std::string out = filter.finish();
  stream = std::move(out);
  return filter.dropped();
}

std::vector<StructureSpan> structure_spans(std::string_view stream) {
  std::vector<StructureSpan> out;
  each_record(stream, [&](unsigned char type, std::size_t at, std::size_t length) {
    if (type == record::kStrName) {
      out.push_back(StructureSpan{strip_nuls(stream.substr(at + kRecordHeader, length - kRecordHeader)), at + length, 0});
    } else if (type == record::kEndStr && !out.empty() && out.back().end == 0) {
      out.back().end = at + length;
    }
  });
  return out;
}

}  // namespace hefesto::tapeout::fill

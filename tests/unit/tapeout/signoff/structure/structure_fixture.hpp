// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Test helpers of the sign-off structural pass: hand-built GDS streams
// (gds::RecordWriter), OASIS files (oasis::Encoder), gzip wrapping, the
// committed fixtures of tests/data/tapeout/signoff/structure/ and a sink
// that records the events it receives.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/gds/stream/gzip.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/gds/stream/records.hpp"
#include "hefesto/oasis/codec/elements.hpp"
#include "hefesto/oasis/codec/encoder.hpp"
#include "hefesto/tapeout/signoff/structure/elements.hpp"
#include "hefesto/tapeout/signoff/structure/scan.hpp"
#include "hefesto/tapeout/signoff/structure/table.hpp"

namespace signoff_test {

namespace gds = hefesto::gds;
namespace oasis = hefesto::oasis;
namespace st = hefesto::tapeout::signoff::structure;
namespace diag = hefesto::diag;

using Bytes = std::vector<std::byte>;

inline void check(const diag::Status& status) {
  if (!status.ok()) {
    throw std::runtime_error(status.error().code + ": " + status.error().text);
  }
}

/// A GDS stream built record by record. Units default to 0.001 um / 1e-9 m.
class GdsBuilder {
 public:
  explicit GdsBuilder(double user = 1e-3, double db = 1e-9) {
    check(writer_.write_int2(gds::RecordType::header, std::array<std::int16_t, 1>{600}));
    check(writer_.write_int2(gds::RecordType::bgnlib, std::array<std::int16_t, 12>{}));
    check(writer_.write_string(gds::RecordType::libname, "lib"));
    check(writer_.write_real8(gds::RecordType::units, std::array<double, 2>{user, db}));
  }

  GdsBuilder& begin(std::string_view name) {
    check(writer_.write_int2(gds::RecordType::bgnstr, std::array<std::int16_t, 12>{}));
    check(writer_.write_string(gds::RecordType::strname, name));
    return *this;
  }

  GdsBuilder& end() {
    check(writer_.write_empty(gds::RecordType::endstr));
    return *this;
  }

  GdsBuilder& boundary(int layer, int datatype, const std::vector<std::array<std::int32_t, 2>>& points,
                       gds::RecordType kind = gds::RecordType::boundary) {
    check(writer_.write_empty(kind));
    check(writer_.write_int2(gds::RecordType::layer, std::array<std::int16_t, 1>{static_cast<std::int16_t>(layer)}));
    const auto type = kind == gds::RecordType::box ? gds::RecordType::boxtype : gds::RecordType::datatype;
    check(writer_.write_int2(type, std::array<std::int16_t, 1>{static_cast<std::int16_t>(datatype)}));
    xy(points);
    check(writer_.write_empty(gds::RecordType::endel));
    return *this;
  }

  /// A closed rectangle BOUNDARY (five points).
  GdsBuilder& rect(int layer, int datatype, std::int32_t x1, std::int32_t y1, std::int32_t x2, std::int32_t y2) {
    return boundary(layer, datatype, {{x1, y1}, {x2, y1}, {x2, y2}, {x1, y2}, {x1, y1}});
  }

  GdsBuilder& box(int layer, int boxtype, std::int32_t x1, std::int32_t y1, std::int32_t x2, std::int32_t y2) {
    return boundary(layer, boxtype, {{x1, y1}, {x2, y1}, {x2, y2}, {x1, y2}, {x1, y1}}, gds::RecordType::box);
  }

  GdsBuilder& path(int layer, int datatype, std::int32_t width, const std::vector<std::array<std::int32_t, 2>>& points,
                   std::int16_t pathtype = 0) {
    check(writer_.write_empty(gds::RecordType::path));
    check(writer_.write_int2(gds::RecordType::layer, std::array<std::int16_t, 1>{static_cast<std::int16_t>(layer)}));
    check(writer_.write_int2(gds::RecordType::datatype,
                             std::array<std::int16_t, 1>{static_cast<std::int16_t>(datatype)}));
    check(writer_.write_int2(gds::RecordType::pathtype, std::array<std::int16_t, 1>{pathtype}));
    check(writer_.write_int4(gds::RecordType::width, std::array<std::int32_t, 1>{width}));
    xy(points);
    check(writer_.write_empty(gds::RecordType::endel));
    return *this;
  }

  GdsBuilder& text(int layer, int texttype, std::int32_t x, std::int32_t y, std::string_view string) {
    check(writer_.write_empty(gds::RecordType::text));
    check(writer_.write_int2(gds::RecordType::layer, std::array<std::int16_t, 1>{static_cast<std::int16_t>(layer)}));
    check(writer_.write_int2(gds::RecordType::texttype,
                             std::array<std::int16_t, 1>{static_cast<std::int16_t>(texttype)}));
    xy({{x, y}});
    check(writer_.write_string(gds::RecordType::string, string));
    check(writer_.write_empty(gds::RecordType::endel));
    return *this;
  }

  GdsBuilder& sref(std::string_view name, std::int32_t x, std::int32_t y, double angle = 0.0, bool reflect = false) {
    check(writer_.write_empty(gds::RecordType::sref));
    check(writer_.write_string(gds::RecordType::sname, name));
    strans(angle, reflect);
    xy({{x, y}});
    check(writer_.write_empty(gds::RecordType::endel));
    return *this;
  }

  GdsBuilder& aref(std::string_view name, std::int16_t columns, std::int16_t rows, std::array<std::int32_t, 2> origin,
                   std::array<std::int32_t, 2> column_step, std::array<std::int32_t, 2> row_step) {
    check(writer_.write_empty(gds::RecordType::aref));
    check(writer_.write_string(gds::RecordType::sname, name));
    check(writer_.write_int2(gds::RecordType::colrow, std::array<std::int16_t, 2>{columns, rows}));
    xy({origin,
        {origin[0] + columns * column_step[0], origin[1] + columns * column_step[1]},
        {origin[0] + rows * row_step[0], origin[1] + rows * row_step[1]}});
    check(writer_.write_empty(gds::RecordType::endel));
    return *this;
  }

  /// Any record, for malformed streams.
  GdsBuilder& raw_empty(gds::RecordType type) {
    check(writer_.write_empty(type));
    return *this;
  }

  /// ENDLIB and the bytes.
  Bytes finish() {
    check(writer_.write_empty(gds::RecordType::endlib));
    check(writer_.flush());
    return sink_.bytes();
  }

  /// The bytes so far, without ENDLIB (a cut-off stream).
  Bytes unfinished() {
    check(writer_.flush());
    return sink_.bytes();
  }

 private:
  void xy(const std::vector<std::array<std::int32_t, 2>>& points) {
    std::vector<std::int32_t> values;
    for (const auto& p : points) {
      values.push_back(p[0]);
      values.push_back(p[1]);
    }
    check(writer_.write_int4(gds::RecordType::xy, values));
  }

  void strans(double angle, bool reflect) {
    if (angle == 0.0 && !reflect) {
      return;
    }
    check(writer_.write_int2(gds::RecordType::strans,
                             std::array<std::int16_t, 1>{static_cast<std::int16_t>(reflect ? 0x8000 : 0)}));
    if (angle != 0.0) {
      check(writer_.write_real8(gds::RecordType::angle, std::array<double, 1>{angle}));
    }
  }

  gds::MemorySink sink_;
  gds::RecordWriter writer_{sink_};
};

/// An OASIS file written by Hefesto's encoder (strict name tables, so the
/// cells are named by reference numbers resolved at END).
class OasisBuilder {
 public:
  explicit OasisBuilder(double unit = 1000.0, bool strict = true) {
    oasis::EncoderOptions options;
    options.unit = unit;
    options.strict = strict;
    options.compress = 0;
    encoder_ = std::make_unique<oasis::Encoder>(sink_, options);
    check(encoder_->begin());
  }

  OasisBuilder& cell(std::string_view name) {
    check(encoder_->begin_cell(name));
    return *this;
  }

  OasisBuilder& rect(std::uint64_t layer, std::uint64_t datatype, std::int64_t x, std::int64_t y, std::int64_t w,
                     std::int64_t h) {
    oasis::Element e;
    e.kind = oasis::ElementKind::rectangle;
    e.layer = layer;
    e.datatype = datatype;
    e.position = {x, y};
    e.size = {w, h};
    return element(e);
  }

  OasisBuilder& placement(std::string_view name, std::int64_t x, std::int64_t y,
                          std::optional<oasis::Repetition> repetition = std::nullopt) {
    oasis::Element e;
    e.kind = oasis::ElementKind::placement;
    e.name = std::string(name);
    e.position = {x, y};
    e.repetition = std::move(repetition);
    return element(e);
  }

  OasisBuilder& element(const oasis::Element& e) {
    check(encoder_->element(e));
    return *this;
  }

  Bytes finish() {
    check(encoder_->finish());
    return sink_.bytes();
  }

 private:
  gds::MemorySink sink_;
  std::unique_ptr<oasis::Encoder> encoder_;
};

/// `plain` as one gzip member.
inline Bytes gzip(const Bytes& plain) {
  auto memory = std::make_unique<gds::MemorySink>();
  gds::MemorySink* inner = memory.get();
  auto sink = gds::make_gzip_sink(std::move(memory), 6);
  check(sink.ok() ? diag::Status{diag::Done{}} : diag::Status{sink.error()});
  check(sink.value()->write(plain));
  check(sink.value()->finish());
  return inner->bytes();
}

/// A source over `bytes`, inflating when they start with the gzip magic.
inline std::unique_ptr<gds::ByteSource> source_of(Bytes bytes) {
  if (gds::is_gzip(bytes)) {
    return gds::make_gzip_source(std::move(bytes));
  }
  return std::make_unique<gds::MemorySource>(std::move(bytes));
}

/// A committed fixture of tests/data/tapeout/signoff/structure/.
inline Bytes fixture(std::string_view name) {
  std::ifstream in(std::string(HEFESTO_TEST_DATA_DIR) + "/" + std::string(name), std::ios::binary);
  if (!in) {
    throw std::runtime_error("missing fixture " + std::string(name));
  }
  const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  Bytes out(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    out[i] = static_cast<std::byte>(text[i]);
  }
  return out;
}

inline diag::Outcome<st::StructureTable> table_of(Bytes bytes, const st::TableOptions& options = {}) {
  auto source = source_of(std::move(bytes));
  return st::build_structure_table(*source, options);
}

/// The table of `bytes`, which must scan.
inline st::StructureTable must_table(Bytes bytes, const st::TableOptions& options = {}) {
  auto table = table_of(std::move(bytes), options);
  if (!table.ok()) {
    throw std::runtime_error(table.error().code + ": " + table.error().text);
  }
  return std::move(table).value();
}

/// Records every event as one line of text.
class RecordingSink final : public st::ElementSink {
 public:
  std::vector<std::string> events;

  diag::Status units(double user, double db) override {
    events.push_back("units " + std::to_string(user) + " " + std::to_string(db * 1e9));
    return diag::Done{};
  }
  diag::Status begin_structure(std::string_view name) override {
    events.push_back("begin " + std::string(name));
    return diag::Done{};
  }
  diag::Status reference(std::string_view name, const st::Transform& t, const st::Lattice& l) override {
    events.push_back("ref " + std::string(name) + " at " + point(t.origin) + " angle " +
                     std::to_string(static_cast<int>(t.angle)) + (t.reflect_x ? " reflect" : "") + " " +
                     std::to_string(l.columns) + "x" + std::to_string(l.rows) + " " + point(l.column_step) + " " +
                     point(l.row_step));
    return diag::Done{};
  }
  diag::Status boundary(st::LayerPair layer, std::span<const st::Point> points) override {
    events.push_back("boundary " + pair(layer) + " " + std::to_string(points.size()));
    return diag::Done{};
  }
  diag::Status box(st::LayerPair layer, std::span<const st::Point> points) override {
    events.push_back("box " + pair(layer) + " " + std::to_string(points.size()));
    return diag::Done{};
  }
  diag::Status path(st::LayerPair layer, std::span<const st::Point> points, const st::PathShape& shape) override {
    events.push_back("path " + pair(layer) + " " + std::to_string(points.size()) + " hw " +
                     std::to_string(shape.half_width) + " ext " + std::to_string(shape.begin_extension) + " " +
                     std::to_string(shape.end_extension));
    return diag::Done{};
  }
  diag::Status text(st::LayerPair layer, st::Point position) override {
    events.push_back("text " + pair(layer) + " at " + point(position));
    return diag::Done{};
  }
  diag::Status end_structure() override {
    events.push_back("end");
    return diag::Done{};
  }

 private:
  static std::string pair(st::LayerPair p) { return std::to_string(p.layer) + "/" + std::to_string(p.type); }
  static std::string point(st::Point p) { return "(" + std::to_string(p.x) + "," + std::to_string(p.y) + ")"; }
};

}  // namespace signoff_test

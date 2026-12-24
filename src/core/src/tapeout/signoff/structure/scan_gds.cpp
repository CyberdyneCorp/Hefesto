// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The GDS record scanner of the structural pass (see
// hefesto/tapeout/signoff/structure/scan.hpp). It keeps the records of one
// element at a time and reports the element at ENDEL. The framing is
// strict: an element outside a structure, a structure inside another, a
// field outside an element or a stream that ends before ENDLIB stops the
// scan with TAPEOUT-SIGNOFF-100 and the byte offset, because the checks run
// on the file that is submitted. Records the checks do not need (library
// header, properties, PLEX, ELFLAGS, PRESENTATION, NODE elements) are read
// and skipped; unknown record types are skipped too.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5).

#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/gds/stream/io.hpp"
#include "hefesto/gds/stream/records.hpp"
#include "hefesto/gds/stream/values.hpp"
#include "hefesto/tapeout/signoff/structure/scan.hpp"
#include "record_cursor.hpp"
#include "scan_internal.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

using gds::RecordType;

constexpr std::uint16_t kReflect = 0x8000;

/// The fields of the element being read.
struct ElementState {
  RecordType kind = RecordType::boundary;
  std::uint64_t offset = 0;
  std::uint64_t layer = 0;
  std::uint64_t type = 0;
  std::vector<Point> xy;
  std::string sname;
  std::int64_t width = 0;
  std::int16_t pathtype = 0;
  std::int64_t begin_extension = 0;
  std::int64_t end_extension = 0;
  std::uint16_t strans = 0;
  double magnification = 1.0;
  double angle = 0.0;
  std::int64_t columns = 1;
  std::int64_t rows = 1;

  void reset(RecordType k, std::uint64_t at) {
    kind = k;
    offset = at;
    layer = 0;
    type = 0;
    xy.clear();
    sname.clear();
    width = 0;
    pathtype = 0;
    begin_extension = 0;
    end_extension = 0;
    strans = 0;
    magnification = 1.0;
    angle = 0.0;
    columns = 1;
    rows = 1;
  }
};

bool starts_element(RecordType t) {
  switch (t) {
    case RecordType::boundary:
    case RecordType::path:
    case RecordType::sref:
    case RecordType::aref:
    case RecordType::text:
    case RecordType::node:
    case RecordType::box:
      return true;
    default:
      return false;
  }
}

bool is_element_field(RecordType t) {
  switch (t) {
    case RecordType::layer:
    case RecordType::datatype:
    case RecordType::texttype:
    case RecordType::boxtype:
    case RecordType::nodetype:
    case RecordType::width:
    case RecordType::pathtype:
    case RecordType::bgnextn:
    case RecordType::endextn:
    case RecordType::sname:
    case RecordType::strans:
    case RecordType::mag:
    case RecordType::angle:
    case RecordType::colrow:
    case RecordType::xy:
    case RecordType::string:
    case RecordType::presentation:
    case RecordType::propattr:
    case RecordType::propvalue:
    case RecordType::elflags:
    case RecordType::plex:
      return true;
    default:
      return false;
  }
}

std::uint64_t unsigned_int2(const RecordView& r) {
  const auto v = gds::i2_at(r.data, 0);
  return v ? static_cast<std::uint16_t>(*v) : 0U;
}

std::int32_t be_int4(const std::byte* p) {
  const std::uint32_t u = (std::to_integer<std::uint32_t>(p[0]) << 24U) | (std::to_integer<std::uint32_t>(p[1]) << 16U) |
                          (std::to_integer<std::uint32_t>(p[2]) << 8U) | std::to_integer<std::uint32_t>(p[3]);
  return static_cast<std::int32_t>(u);
}

std::int64_t int4_or_zero(const RecordView& r) {
  const auto v = gds::i4_at(r.data, 0);
  return v ? *v : 0;
}

class GdsScanner {
 public:
  GdsScanner(gds::ByteSource& source, const ScanLimits& limits, ElementSink& sink)
      : reader_(source), names_(limits), sink_(sink) {}

  diag::Status run() {
    RecordView r;
    for (;;) {
      if (!reader_.next(r)) {
        if (reader_.error()) {
          return *reader_.error();
        }
        return malformed(reader_.position(), "the stream ends before ENDLIB");
      }
      if (static_cast<RecordType>(r.type) == RecordType::endlib) {
        return library_end(r);
      }
      auto status = on_record(r);
      if (!status.ok()) {
        return status;
      }
    }
  }

 private:
  diag::Status library_end(const RecordView& r) {
    if (in_structure_ || pending_name_) {
      return malformed(r.offset, "ENDLIB inside a structure");
    }
    return diag::Done{};
  }

  diag::Status on_record(const RecordView& r) {
    const auto t = static_cast<RecordType>(r.type);
    if (open_) {
      return on_element_record(r, t);
    }
    if (starts_element(t)) {
      if (!in_structure_) {
        return malformed(r.offset, "an element outside a structure");
      }
      open_ = true;
      element_.reset(t, r.offset);
      return diag::Done{};
    }
    if (is_element_field(t) || t == RecordType::endel) {
      return malformed(r.offset, "an element record outside an element");
    }
    return on_library_record(r, t);
  }

  diag::Status on_library_record(const RecordView& r, RecordType t) {
    switch (t) {
      case RecordType::units:
        return sink_.units(gds::r8_at(r.data, 0).value_or(0.0), gds::r8_at(r.data, 1).value_or(0.0));
      case RecordType::bgnstr:
        if (in_structure_ || pending_name_) {
          return malformed(r.offset, "BGNSTR inside a structure");
        }
        pending_name_ = true;
        return diag::Done{};
      case RecordType::strname:
        return begin_structure(r);
      case RecordType::endstr:
        if (!in_structure_) {
          return malformed(r.offset, "ENDSTR outside a structure");
        }
        in_structure_ = false;
        return sink_.end_structure();
      default:
        return diag::Done{};  // header, library and unknown records
    }
  }

  diag::Status begin_structure(const RecordView& r) {
    if (!pending_name_) {
      return malformed(r.offset, "STRNAME without BGNSTR");
    }
    pending_name_ = false;
    std::string name = gds::string_value(r.data);
    auto admitted = names_.structure(name);
    if (!admitted.ok()) {
      return admitted;
    }
    in_structure_ = true;
    return sink_.begin_structure(name);
  }

  diag::Status on_element_record(const RecordView& r, RecordType t) {
    if (t == RecordType::endel) {
      open_ = false;
      return finish_element();
    }
    if (starts_element(t) || is_structure_record(t)) {
      return malformed(r.offset, "an element without ENDEL");
    }
    if (!is_element_field(t)) {
      return diag::Done{};  // a library or unknown record inside an element
    }
    return on_field(r, t);
  }

  static bool is_structure_record(RecordType t) {
    return t == RecordType::bgnstr || t == RecordType::strname || t == RecordType::endstr;
  }

  diag::Status on_field(const RecordView& r, RecordType t) {
    switch (t) {
      case RecordType::layer:
        element_.layer = unsigned_int2(r);
        break;
      case RecordType::datatype:
      case RecordType::texttype:
      case RecordType::boxtype:
      case RecordType::nodetype:
        element_.type = unsigned_int2(r);
        break;
      case RecordType::xy:
        read_xy(r);
        break;
      case RecordType::sname:
        return read_sname(r);
      default:
        on_shape_field(r, t);
        on_transform_field(r, t);
        break;
    }
    return diag::Done{};
  }

  void on_shape_field(const RecordView& r, RecordType t) {
    switch (t) {
      case RecordType::width:
        element_.width = int4_or_zero(r);
        break;
      case RecordType::pathtype:
        element_.pathtype = gds::i2_at(r.data, 0).value_or(0);
        break;
      case RecordType::bgnextn:
        element_.begin_extension = int4_or_zero(r);
        break;
      case RecordType::endextn:
        element_.end_extension = int4_or_zero(r);
        break;
      default:
        break;
    }
  }

  void on_transform_field(const RecordView& r, RecordType t) {
    switch (t) {
      case RecordType::strans:
        element_.strans = static_cast<std::uint16_t>(gds::i2_at(r.data, 0).value_or(0));
        break;
      case RecordType::mag:
        element_.magnification = gds::r8_at(r.data, 0).value_or(1.0);
        break;
      case RecordType::angle:
        element_.angle = gds::r8_at(r.data, 0).value_or(0.0);
        break;
      case RecordType::colrow:
        element_.columns = gds::i2_at(r.data, 0).value_or(0);
        element_.rows = gds::i2_at(r.data, 1).value_or(0);
        break;
      default:
        break;
    }
  }

  // The pairs of big-endian int4 values, decoded in place (a trailing
  // unpaired value or partial word is ignored, as gds::i4_values does).
  void read_xy(const RecordView& r) {
    const std::size_t points = r.data.size() / 8;
    element_.xy.resize(points);
    const std::byte* p = r.data.data();
    for (std::size_t i = 0; i < points; ++i, p += 8) {
      element_.xy[i] = Point{be_int4(p), be_int4(p + 4)};
    }
  }

  diag::Status read_sname(const RecordView& r) {
    element_.sname = gds::string_value(r.data);
    return names_.reference(element_.sname);
  }

  diag::Status finish_element() {
    const LayerPair layer{element_.layer, element_.type};
    switch (element_.kind) {
      case RecordType::boundary:
        return sink_.boundary(layer, element_.xy);
      case RecordType::box:
        return sink_.box(layer, element_.xy);
      case RecordType::path:
        return sink_.path(layer, element_.xy, path_shape());
      case RecordType::text:
        if (element_.xy.empty()) {
          return malformed(element_.offset, "a TEXT element without XY");
        }
        return sink_.text(layer, element_.xy.front());
      case RecordType::sref:
      case RecordType::aref:
        return finish_reference();
      default:
        return diag::Done{};  // NODE: not mask geometry
    }
  }

  [[nodiscard]] PathShape path_shape() const {
    const std::int64_t half = std::llabs(element_.width) / 2;
    switch (element_.pathtype) {
      case 1:
      case 2:
        return PathShape{half, half, half};
      case 4:
        return PathShape{half, element_.begin_extension, element_.end_extension};
      default:
        return PathShape{half, 0, 0};
    }
  }

  diag::Status finish_reference() {
    if (element_.xy.empty()) {
      return malformed(element_.offset, "a reference without XY");
    }
    Transform transform;
    transform.reflect_x = (element_.strans & kReflect) != 0;
    transform.magnification = element_.magnification;
    transform.angle = element_.angle;
    transform.origin = element_.xy.front();
    if (element_.kind == RecordType::sref) {
      return sink_.reference(element_.sname, transform, Lattice{});
    }
    if (element_.xy.size() < 3 || element_.columns <= 0 || element_.rows <= 0) {
      return malformed(element_.offset, "an AREF without COLROW or three XY points");
    }
    const Point p1 = element_.xy[0];
    const Point p2 = element_.xy[1];
    const Point p3 = element_.xy[2];
    Lattice lattice;
    lattice.columns = static_cast<std::uint64_t>(element_.columns);
    lattice.rows = static_cast<std::uint64_t>(element_.rows);
    lattice.column_step = Point{(p2.x - p1.x) / element_.columns, (p2.y - p1.y) / element_.columns};
    lattice.row_step = Point{(p3.x - p1.x) / element_.rows, (p3.y - p1.y) / element_.rows};
    return sink_.reference(element_.sname, transform, lattice);
  }

  RecordCursor reader_;
  NameLimiter names_;
  ElementSink& sink_;
  ElementState element_;
  bool in_structure_ = false;
  bool pending_name_ = false;
  bool open_ = false;
};

}  // namespace

diag::Status scan_gds(gds::ByteSource& source, const ScanLimits& limits, ElementSink& sink) {
  GdsScanner scanner(source, limits, sink);
  return scanner.run();
}

}  // namespace hefesto::tapeout::signoff::structure

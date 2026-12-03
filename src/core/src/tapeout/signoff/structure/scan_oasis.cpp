// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The OASIS scanner of the structural pass and the format detection (see
// hefesto/tapeout/signoff/structure/scan.hpp). Pass 1 decodes the file to
// END for its name tables; pass 2 rewinds the source and reports each cell
// through the sink with its names resolved (an unknown reference number
// reads "#<n>", as the OASIS reader names it). A decoding error of either
// pass stops the scan with TAPEOUT-SIGNOFF-104 and the decoder's text.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5,
// Q-TAPEOUT-53).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/gds/stream/io.hpp"
#include "hefesto/oasis/codec/decoder.hpp"
#include "hefesto/oasis/codec/elements.hpp"
#include "hefesto/tapeout/signoff/structure/scan.hpp"
#include "scan_internal.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

constexpr std::string_view kOasisMagic = "%SEMI-OASIS\r\n";

diag::Diagnostic decode_error(const diag::Diagnostic& inner) {
  return diag::make(kOasisCode, "The OASIS input cannot be decoded: " + inner.code + ": " + inner.text);
}

Point point_of(oasis::Point64 p) {
  return Point{p.x, p.y};
}

bool is_grid(const oasis::Repetition& r) {
  return r.type == 1 || r.type == 2 || r.type == 3 || r.type == 8 || r.type == 9;
}

void add_unique(std::vector<Point>& out, Point p) {
  if (std::find(out.begin(), out.end(), p) == out.end()) {
    out.push_back(p);
  }
}

/// A large grid: the extreme instances and the first step along each axis.
std::vector<Point> grid_summary(const oasis::Repetition& r) {
  const std::array<std::array<std::uint64_t, 2>, 6> picks{{{0, 0},
                                                             {1, 0},
                                                             {r.columns - 1, 0},
                                                             {0, 1},
                                                             {0, r.rows - 1},
                                                             {r.columns - 1, r.rows - 1}}};
  std::vector<Point> out;
  for (const auto& [i, j] : picks) {
    const Point c{sat_mul(i, r.column_step.x), sat_mul(i, r.column_step.y)};
    const Point w{sat_mul(j, r.row_step.x), sat_mul(j, r.row_step.y)};
    if (i < r.columns && j < r.rows) {
      add_unique(out, sat_add(c, w));
    }
  }
  return out;
}

/// A large list: the first instance and those at the extreme x and y
/// offsets, which give the exact bounding box of every instance.
std::vector<Point> list_summary(const oasis::Repetition& r, std::uint64_t count) {
  const Point first = point_of(oasis::offset_at(r, 0));
  std::array<Point, 4> extreme{first, first, first, first};  // min x, max x, min y, max y
  for (std::uint64_t i = 1; i < count; ++i) {
    const Point p = point_of(oasis::offset_at(r, i));
    extreme[0] = p.x < extreme[0].x ? p : extreme[0];
    extreme[1] = p.x > extreme[1].x ? p : extreme[1];
    extreme[2] = p.y < extreme[2].y ? p : extreme[2];
    extreme[3] = p.y > extreme[3].y ? p : extreme[3];
  }
  std::vector<Point> out{first};
  for (const Point& p : extreme) {
    add_unique(out, p);
  }
  return out;
}

/// The offsets at which an element is reported (scan.hpp): every instance
/// of a repetition of at most kMaxExpandedRepetition instances, else the
/// grid or list summary.
std::vector<Point> instance_offsets(const std::optional<oasis::Repetition>& repetition) {
  if (!repetition) {
    return {Point{}};
  }
  const oasis::Repetition& r = *repetition;
  const std::uint64_t count = oasis::instance_count(r);
  if (count > kMaxExpandedRepetition) {
    return is_grid(r) ? grid_summary(r) : list_summary(r, count);
  }
  std::vector<Point> out;
  for (std::uint64_t i = 0; i < count; ++i) {
    out.push_back(point_of(oasis::offset_at(r, i)));
  }
  return out;
}

/// The list-repetition instances one pass has decoded (Q-TAPEOUT-95): the
/// decoder hands over the whole modal list again for every element that
/// reuses it, so each use is charged.
class ListBudget {
 public:
  explicit ListBudget(std::uint64_t max) : max_(max) {}

  [[nodiscard]] diag::Status charge(const oasis::Record& r) {
    if (!r.element || !r.element->repetition || is_grid(*r.element->repetition)) {
      return diag::Done{};
    }
    const std::uint64_t count = oasis::instance_count(*r.element->repetition);
    if (count > max_ - used_) {
      return diag::make(kListInstancesCode, "The OASIS input repeats elements over more than " +
                                                std::to_string(max_) +
                                                " list-repetition instances, the structural pass limit.");
    }
    used_ += count;
    return diag::Done{};
  }

 private:
  std::uint64_t max_;
  std::uint64_t used_ = 0;
};

/// Pass 1: the name tables, or the decoding error.
diag::Outcome<oasis::NameTables> read_names(gds::ByteSource& source, const ScanLimits& limits) {
  oasis::Decoder decoder(source);
  ListBudget budget(limits.max_list_instances);
  for (;;) {
    auto record = decoder.next();
    if (!record.ok()) {
      return decode_error(record.error());
    }
    if (!record.value()) {
      return decoder.names();
    }
    auto charged = budget.charge(*record.value());
    if (!charged.ok()) {
      return charged.error();
    }
  }
}

class OasisScanner {
 public:
  OasisScanner(const oasis::NameTables& names, const ScanLimits& limits, ElementSink& sink)
      : names_(names), limits_(limits), sink_(sink) {}

  diag::Status run(gds::ByteSource& source) {
    oasis::Decoder decoder(source);
    for (;;) {
      auto record = decoder.next();
      if (!record.ok()) {
        return decode_error(record.error());
      }
      if (!record.value()) {
        return close_cell();
      }
      auto status = budget_.charge(*record.value());
      if (status.ok()) {
        status = on_record(*record.value());
      }
      if (!status.ok()) {
        return status;
      }
    }
  }

 private:
  diag::Status on_record(const oasis::Record& r) {
    switch (r.id) {
      case oasis::RecordId::start:
        return start(r);
      case oasis::RecordId::cell_by_name:
      case oasis::RecordId::cell_by_reference:
        return begin_cell(r);
      case oasis::RecordId::end:
        return close_cell();
      default:
        return in_cell_ && r.element ? on_element(*r.element) : diag::Status{diag::Done{}};
    }
  }

  diag::Status start(const oasis::Record& r) {
    const double unit = r.start ? r.start->unit : 0.0;
    if (!(std::isfinite(unit) && unit > 0.0)) {
      return diag::make(kOasisCode, "The OASIS input cannot be decoded: the START unit is not a positive number.");
    }
    return sink_.units(1.0 / unit, 1e-6 / unit);
  }

  diag::Status begin_cell(const oasis::Record& r) {
    auto closed = close_cell();
    if (!closed.ok()) {
      return closed;
    }
    const std::string name = cell_name(r.name, r.reference);
    auto admitted = limiter_.structure(name);
    if (!admitted.ok()) {
      return admitted;
    }
    in_cell_ = true;
    return sink_.begin_structure(name);
  }

  diag::Status close_cell() {
    if (!in_cell_) {
      return diag::Done{};
    }
    in_cell_ = false;
    return sink_.end_structure();
  }

  [[nodiscard]] std::string cell_name(const std::string& inline_name, const std::optional<std::uint64_t>& ref) const {
    if (!ref) {
      return inline_name;
    }
    const auto found = names_.cellnames.find(*ref);
    return found != names_.cellnames.end() ? found->second : "#" + std::to_string(*ref);
  }

  diag::Status on_element(const oasis::Element& e) {
    switch (e.kind) {
      case oasis::ElementKind::placement:
        return placement(e);
      case oasis::ElementKind::text:
        return each_offset(e, [&](Point at) { return sink_.text(layer_of(e), sat_add(point_of(e.position), at)); });
      case oasis::ElementKind::rectangle:
      case oasis::ElementKind::polygon:
      case oasis::ElementKind::trapezoid:
      case oasis::ElementKind::ctrapezoid:
        return outline_shape(e);
      case oasis::ElementKind::path:
        return path(e);
      case oasis::ElementKind::circle:
        return circle(e);
      default:
        return diag::Done{};  // XGEOMETRY, XELEMENT: no geometry the checks read
    }
  }

  static LayerPair layer_of(const oasis::Element& e) {
    return LayerPair{e.layer, e.datatype};
  }

  template <typename Report>
  diag::Status each_offset(const oasis::Element& e, Report report) {
    for (const Point& at : instance_offsets(e.repetition)) {
      auto status = report(at);
      if (!status.ok()) {
        return status;
      }
    }
    return diag::Done{};
  }

  /// `relative` moved to the element position plus `at`.
  void place(const oasis::Element& e, const std::vector<oasis::Point64>& relative, Point at) {
    points_.clear();
    const Point base = sat_add(point_of(e.position), at);
    for (const oasis::Point64& p : relative) {
      points_.push_back(sat_add(base, point_of(p)));
    }
  }

  diag::Status outline_shape(const oasis::Element& e) {
    const std::vector<oasis::Point64> outline = oasis::outline(e);
    if (outline.empty()) {
      return diag::Done{};  // an invalid CTRAPEZOID type: the decoder reported it
    }
    return each_offset(e, [&](Point at) {
      place(e, outline, at);
      return sink_.boundary(layer_of(e), points_);
    });
  }

  diag::Status path(const oasis::Element& e) {
    std::vector<oasis::Point64> centerline;
    centerline.reserve(e.points.size() + 1);
    centerline.push_back(oasis::Point64{});
    centerline.insert(centerline.end(), e.points.begin(), e.points.end());
    const PathShape shape{e.half_width, e.start_extension, e.end_extension};
    return each_offset(e, [&](Point at) {
      place(e, centerline, at);
      return sink_.path(layer_of(e), points_, shape);
    });
  }

  diag::Status circle(const oasis::Element& e) {
    const std::int64_t r = e.radius;
    const std::vector<oasis::Point64> corners{{-r, -r}, {r, -r}, {r, r}, {-r, r}};
    return each_offset(e, [&](Point at) {
      place(e, corners, at);
      return sink_.box(layer_of(e), points_);
    });
  }

  diag::Status placement(const oasis::Element& e) {
    const std::string name = cell_name(e.name, e.reference);
    auto admitted = limiter_.reference(name);
    if (!admitted.ok()) {
      return admitted;
    }
    Transform t;
    t.reflect_x = e.flip;
    t.magnification = e.magnification;
    t.angle = e.angle;
    t.origin = point_of(e.position);
    if (!e.repetition || !is_grid(*e.repetition)) {
      return list_placement(e, name, t);
    }
    const oasis::Repetition& r = *e.repetition;
    return sink_.reference(name, t, Lattice{r.columns, r.rows, point_of(r.column_step), point_of(r.row_step)});
  }

  /// One plain reference per reported instance (at most five for a large
  /// list), never one per list instance.
  diag::Status list_placement(const oasis::Element& e, const std::string& name, Transform t) {
    const Point origin = t.origin;
    return each_offset(e, [&](Point at) {
      t.origin = sat_add(origin, at);
      return sink_.reference(name, t, Lattice{});
    });
  }

  const oasis::NameTables& names_;
  const ScanLimits& limits_;
  ElementSink& sink_;
  NameLimiter limiter_{limits_};
  ListBudget budget_{limits_.max_list_instances};
  std::vector<Point> points_;
  bool in_cell_ = false;
};

}  // namespace

diag::Outcome<InputFormat> detect_format(gds::ByteSource& source) {
  std::array<std::byte, kOasisMagic.size()> head{};
  std::size_t got = 0;
  while (got < head.size()) {
    auto n = source.read(std::span<std::byte>(head).subspan(got));
    if (!n.ok()) {
      return n.error();
    }
    if (n.value() == 0) {
      break;
    }
    got += n.value();
  }
  auto rewound = source.seek(0);
  if (!rewound.ok()) {
    return rewound.error();
  }
  const std::string_view text(reinterpret_cast<const char*>(head.data()), got);
  return text == kOasisMagic ? InputFormat::oasis : InputFormat::gds;
}

diag::Status scan_oasis(gds::ByteSource& source, const ScanLimits& limits, ElementSink& sink) {
  const std::uint64_t start = source.position();
  auto names = read_names(source, limits);
  if (!names.ok()) {
    return names.error();
  }
  auto rewound = source.seek(start);
  if (!rewound.ok()) {
    return rewound.error();
  }
  OasisScanner scanner(names.value(), limits, sink);
  return scanner.run(source);
}

diag::Status scan_input(gds::ByteSource& source, const ScanLimits& limits, ElementSink& sink) {
  auto format = detect_format(source);
  if (!format.ok()) {
    return format.error();
  }
  return format.value() == InputFormat::oasis ? scan_oasis(source, limits, sink) : scan_gds(source, limits, sink);
}

}  // namespace hefesto::tapeout::signoff::structure

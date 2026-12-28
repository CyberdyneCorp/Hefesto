// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The text form of a report (openspec/changes/m10-diff-collab design D6):
// one line per change, `<cell>: <category> <change> <detail>`, in the JSON
// order; coordinates in lambda (Q-COLLAB-3, -24). Regions are not listed.
//
// Owner: DIFF.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "hefesto/collab/report/report.hpp"

namespace hefesto::collab {

namespace {

// A 128-bit integer (GCC and Clang): `v * num` of 64-bit values never
// overflows in it. __extension__ keeps -Wpedantic quiet.
__extension__ typedef __int128 Wide;

std::string wide_text(Wide v) {
  if (v == 0) {
    return "0";
  }
  const bool negative = v < 0;
  std::string digits;
  for (Wide m = negative ? -v : v; m > 0; m /= 10) {
    digits.insert(digits.begin(), static_cast<char>('0' + static_cast<int>(m % 10)));
  }
  return negative ? "-" + digits : digits;
}

Wide wide_gcd(Wide a, Wide b) {
  a = a < 0 ? -a : a;
  while (b != 0) {
    const Wide r = a % b;
    a = b;
    b = r;
  }
  return a;
}

// The number of decimal places that make n/d exact, or -1 when d has a
// prime factor other than 2 and 5.
int decimal_places(Wide d) {
  int twos = 0;
  int fives = 0;
  for (; d % 2 == 0; d /= 2) {
    ++twos;
  }
  for (; d % 5 == 0; d /= 5) {
    ++fives;
  }
  return d == 1 ? std::max(twos, fives) : -1;
}

std::string decimal_text(Wide n, Wide d, int places) {
  Wide scale = 1;
  for (int k = 0; k < places; ++k) {
    scale *= 10;
  }
  const Wide scaled = n * (scale / d);
  const bool negative = scaled < 0;
  std::string digits = wide_text(negative ? -scaled : scaled);
  if (digits.size() <= static_cast<std::size_t>(places)) {
    digits.insert(0, static_cast<std::size_t>(places) - digits.size() + 1, '0');
  }
  digits.insert(digits.size() - static_cast<std::size_t>(places), ".");
  return negative ? "-" + digits : digits;
}

class Lines {
 public:
  Lines(const Report& report, const CellReport& cell) : grid_(report.scale), cell_(cell.name) {}

  void line(std::string_view category, std::string_view change, const std::string& detail) {
    out += cell_ + ": " + std::string{category} + " " + std::string{change} + (detail.empty() ? "" : " " + detail) +
           "\n";
  }

  [[nodiscard]] std::string coords(const Box& b) const {
    return lambda_text(b.l, grid_) + " " + lambda_text(b.b, grid_) + " " + lambda_text(b.r, grid_) + " " +
           lambda_text(b.t, grid_);
  }

  [[nodiscard]] std::string transform(const std::array<std::int64_t, 6>& t) const {
    return std::to_string(t[0]) + " " + std::to_string(t[1]) + " " + lambda_text(t[2], grid_) + " " +
           std::to_string(t[3]) + " " + std::to_string(t[4]) + " " + lambda_text(t[5], grid_);
  }

  [[nodiscard]] std::string array(const std::array<std::int64_t, 6>& a) const {
    return std::to_string(a[0]) + " " + std::to_string(a[1]) + " " + lambda_text(a[2], grid_) + " " +
           std::to_string(a[3]) + " " + std::to_string(a[4]) + " " + lambda_text(a[5], grid_);
  }

  std::string out;

 private:
  Grid grid_;
  std::string cell_;
};

void paint_lines(const PaintDiff& p, Lines& lines) {
  for (const Box& b : p.added) {
    lines.line("paint", "added", p.type + " " + lines.coords(b));
  }
  for (const Tri& t : p.added_tris) {
    lines.line("paint", "added", p.type + " " + lines.coords(t.box) + " " + std::string{corner_name(t.corner)});
  }
  for (const Box& b : p.removed) {
    lines.line("paint", "removed", p.type + " " + lines.coords(b));
  }
  for (const Tri& t : p.removed_tris) {
    lines.line("paint", "removed", p.type + " " + lines.coords(t.box) + " " + std::string{corner_name(t.corner)});
  }
}

std::string instance_detail(const InstanceDiff& d, const Lines& lines) {
  switch (d.change) {
    case InstanceChange::added:
      return d.id + " of " + d.to->child;
    case InstanceChange::removed:
      return d.id + " of " + d.from->child;
    case InstanceChange::renamed:
      return d.from->id + " -> " + d.to->id;
    case InstanceChange::array:
      return d.id + " array " + lines.array(d.from->array) + " -> " + lines.array(d.to->array);
    case InstanceChange::moved:
    case InstanceChange::transformed:
      return d.id + " transform " + lines.transform(d.from->transform) + " -> " + lines.transform(d.to->transform);
  }
  return d.id;
}

std::string_view instance_change(InstanceChange c) {
  constexpr std::string_view kNames[] = {"added", "removed", "moved", "transformed", "array", "renamed"};
  return kNames[static_cast<std::size_t>(c)];
}

std::string_view record_change(RecordChange c) {
  constexpr std::string_view kNames[] = {"added", "removed", "changed"};
  return kNames[static_cast<std::size_t>(c)];
}

void label_line(const LabelDiff& d, Lines& lines) {
  const LabelRec& l = d.to ? *d.to : *d.from;
  if (l.is_port) {
    lines.line("port", record_change(d.change), "\"" + l.text + "\" " + std::to_string(l.port_index));
    return;
  }
  const Box at{l.rect[0], l.rect[1], l.rect[2], l.rect[3]};
  lines.line("label", record_change(d.change), "\"" + l.text + "\" " + l.type + " " + lines.coords(at));
}

std::string named_detail(const NamedDiff& d) {
  switch (d.change) {
    case RecordChange::added:
      return d.name + " \"" + *d.to + "\"";
    case RecordChange::removed:
      return d.name + " \"" + *d.from + "\"";
    case RecordChange::changed:
      return d.name + " \"" + *d.from + "\" -> \"" + *d.to + "\"";
  }
  return d.name;
}

void cell_lines(const Report& report, const CellReport& cell, std::string& out) {
  Lines lines{report, cell};
  if (cell.status == CellStatus::added || cell.status == CellStatus::removed) {
    lines.line("cell", cell.status == CellStatus::added ? "added" : "removed", "");
  }
  for (const PaintDiff& p : cell.paint) {
    paint_lines(p, lines);
  }
  for (const InstanceDiff& d : cell.instances) {
    lines.line("instance", instance_change(d.change), instance_detail(d, lines));
  }
  for (const LabelDiff& d : cell.labels) {
    label_line(d, lines);
  }
  for (const NamedDiff& d : cell.properties) {
    lines.line("property", record_change(d.change), named_detail(d));
  }
  for (const NamedDiff& d : cell.elements) {
    lines.line("element", record_change(d.change), named_detail(d));
  }
  if (report.metadata) {
    for (const MetadataDiff& d : cell.metadata) {
      lines.line("metadata", "changed", d.item + " " + d.from + " -> " + d.to);
    }
  }
  out += lines.out;
}

}  // namespace

std::string lambda_text(std::int64_t v, const Grid& grid) {
  Wide n = Wide{v} * grid.num;
  Wide d = grid.den;
  const Wide g = wide_gcd(n, d);
  if (g > 1) {
    n /= g;
    d /= g;
  }
  if (d == 1) {
    return wide_text(n);
  }
  const int places = decimal_places(d);
  return places < 0 ? wide_text(n) + "/" + wide_text(d) : decimal_text(n, d, places);
}

std::string to_text(const Report& report) {
  std::string out;
  for (const CellReport& cell : report.cells) {
    cell_lines(report, cell, out);
  }
  return out;
}

}  // namespace hefesto::collab

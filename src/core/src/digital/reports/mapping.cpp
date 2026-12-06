// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Mapping violations to layout (hefesto/digital/reports/mapping.hpp;
// digital-flow-results "Mapping results to layout"). Native.
//
// Owner: RESULTS.

#include "hefesto/digital/reports/mapping.hpp"

#include <algorithm>
#include <map>

#include "digital/reports/text_util.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/place/place.hpp"

namespace hefesto::digital::reports {

namespace {

__extension__ typedef __int128 Wide;  // NOLINT(modernize-use-using): __extension__ needs the typedef form

constexpr int kMaxDigits = 18;
constexpr int kMaxExponent = 18;
// Products stay below this bound (int128 holds about 1.7e38).
const Wide kWideBound = static_cast<Wide>(1'000'000'000'000'000'000) * 10'000'000'000'000'000;  // 1e34

struct Decimal {
  Wide mantissa = 0;
  int exponent = 0;  // value = mantissa * 10^exponent
};

// numerator * 10^n; false when it leaves the bound (the value is then
// outside the plane, whatever the denominator).
bool scale_up(Wide& numerator, int n) {
  for (int i = 0; i < n; ++i) {
    if (numerator > kWideBound || numerator < -kWideBound) {
      return false;
    }
    numerator *= 10;
  }
  return true;
}

// numerator / 10^n kept as a fraction: the denominator grows while it can,
// then the numerator shrinks (an inexact, off-grid value of crafted input).
void scale_down(Wide& numerator, Wide& denominator, int n, bool& inexact) {
  for (int i = 0; i < n; ++i) {
    if (denominator <= kWideBound) {
      denominator *= 10;
    } else {
      inexact = inexact || numerator % 10 != 0;
      numerator /= 10;
    }
  }
}

bool add_digit(Decimal& d, char c, int& count) {
  if (d.mantissa == 0 && c == '0') {
    return true;  // leading zeros carry no precision
  }
  if (++count > kMaxDigits) {
    return false;
  }
  d.mantissa = d.mantissa * 10 + (c - '0');
  return true;
}

// The exponent part "e-3" from `pos`; false when malformed or too large.
bool exponent_part(std::string_view text, std::size_t pos, int& out) {
  if (pos == text.size()) {
    return true;
  }
  ++pos;  // 'e' / 'E' (detail::is_number checked the shape)
  const bool negative = text[pos] == '-';
  if (text[pos] == '-' || text[pos] == '+') {
    ++pos;
  }
  int value = 0;
  for (; pos < text.size(); ++pos) {
    value = value * 10 + (text[pos] - '0');
    if (value > kMaxExponent) {
      return false;
    }
  }
  out = negative ? -value : value;
  return true;
}

std::optional<Decimal> parse_decimal(std::string_view text) {
  if (!detail::is_number(text)) {
    return std::nullopt;
  }
  const bool negative = text.front() == '-';
  std::size_t pos = (text.front() == '-' || text.front() == '+') ? 1 : 0;
  Decimal d;
  int count = 0;
  bool fraction = false;
  for (; pos < text.size() && text[pos] != 'e' && text[pos] != 'E'; ++pos) {
    if (text[pos] == '.') {
      fraction = true;
      continue;
    }
    if (!add_digit(d, text[pos], count)) {
      return std::nullopt;
    }
    d.exponent -= fraction ? 1 : 0;
  }
  int exponent = 0;
  if (!exponent_part(text, pos, exponent)) {
    return std::nullopt;
  }
  d.exponent += exponent;
  d.mantissa = negative ? -d.mantissa : d.mantissa;
  return d;
}

Wide round_half_away(Wide numerator, Wide denominator, bool& off_grid) {
  const Wide quotient = numerator / denominator;
  const Wide remainder = numerator % denominator;
  off_grid = remainder != 0;
  const Wide twice = (remainder < 0 ? -remainder : remainder) * 2;
  if (twice >= denominator) {
    return quotient + (numerator < 0 ? -1 : 1);
  }
  return quotient;
}

bool is_net_located(const Violation& v) noexcept {
  return v.shape == Shape::none && (!v.net.empty() || !v.pin.empty());
}

class Mapper {
 public:
  Mapper(const InternalScale& scale, const NetLocator* nets, MappedReport& out)
      : scale_(scale), nets_(nets), out_(out) {}

  void map(const Report& report) {
    std::map<std::string, std::size_t> category_index;
    for (std::size_t i = 0; i < report.violations.size(); ++i) {
      const Violation& v = report.violations[i];
      MappedViolation m;
      m.index = i;
      m.category = v.category;
      m.text = v.description.empty() ? v.category : v.category + ": " + v.description;
      locate(v, m);
      count(category_index, v.category);
      out_.items.push_back(std::move(m));
    }
  }

 private:
  void locate(const Violation& v, MappedViolation& m) {
    if (v.shape != Shape::none) {
      geometric(v, m);
    } else if (is_net_located(v)) {
      by_name(v, m);
    }
  }

  void geometric(const Violation& v, MappedViolation& m) {
    std::vector<db::Point> points;
    for (const UmPoint& p : v.points) {
      const auto x = coordinate(p.x);
      const auto y = coordinate(p.y);
      if (!x || !y) {
        return;  // not a number or outside the plane: listed without a location
      }
      points.push_back(db::Point{*x, *y});
    }
    if (points.empty()) {
      return;
    }
    db::Rect box{points[0].x, points[0].y, points[0].x, points[0].y};
    for (const db::Point& p : points) {
      box.x0 = std::min(box.x0, p.x);
      box.y0 = std::min(box.y0, p.y);
      box.x1 = std::max(box.x1, p.x);
      box.y1 = std::max(box.y1, p.y);
    }
    m.area = box;
    if (v.shape != Shape::box) {
      m.points = std::move(points);
    }
  }

  void by_name(const Violation& v, MappedViolation& m) {
    if (nets_ == nullptr) {
      no_def_note();
      return;
    }
    const std::size_t slash = v.pin.find('/');
    if (slash != std::string::npos) {
      m.area = nets_->pin_area(std::string_view{v.pin}.substr(0, slash), std::string_view{v.pin}.substr(slash + 1));
    }
    if (!m.area && !v.net.empty()) {
      m.area = nets_->net_area(v.net);
    }
  }

  std::optional<db::Coord> coordinate(const std::string& text) {
    bool off = false;
    const auto value = microns_to_internal(text, scale_, off);
    if (value && off && !warned_off_grid_) {
      warned_off_grid_ = true;
      out_.diagnostics.push_back(diag::make(
          codes::kResultOffGrid, "The report coordinate " + text +
                                     " um is not on the internal grid; it was rounded half away from zero (reported "
                                     "once per report)."));
    }
    return value;
  }

  void no_def_note() {
    if (noted_no_def_) {
      return;
    }
    noted_no_def_ = true;
    out_.diagnostics.push_back(diag::make(
        codes::kNoLocation, "The final DEF is needed to locate nets; violations located by net or pin are listed "
                            "without a location."));
  }

  void count(std::map<std::string, std::size_t>& index, const std::string& category) {
    const auto [it, inserted] = index.try_emplace(category, out_.categories.size());
    if (inserted) {
      out_.categories.push_back(CategoryCount{category, 0, true});
    }
    ++out_.categories[it->second].count;
  }

  const InternalScale& scale_;
  const NetLocator* nets_;
  MappedReport& out_;
  bool warned_off_grid_ = false;
  bool noted_no_def_ = false;
};

}  // namespace

InternalScale internal_scale(const editor::EditorState& editor) {
  const PlacementGrid grid = placement_grid(editor);
  return InternalScale{grid.nm_per_unit_num, grid.nm_per_unit_den};
}

std::optional<db::Coord> microns_to_internal(std::string_view um, const InternalScale& scale, bool& off_grid) {
  off_grid = false;
  const auto d = parse_decimal(um);
  if (!d || scale.nm_per_unit_num <= 0 || scale.nm_per_unit_den <= 0) {
    return std::nullopt;
  }
  // units = um * 1000 * den / num, with um = mantissa * 10^exponent.
  const int shift = d->exponent + 3;
  Wide numerator = d->mantissa * scale.nm_per_unit_den;
  Wide denominator = scale.nm_per_unit_num;
  bool inexact = false;
  if (shift >= 0 && !scale_up(numerator, shift)) {
    return std::nullopt;
  }
  if (shift < 0) {
    scale_down(numerator, denominator, -shift, inexact);
  }
  const Wide units = round_half_away(numerator, denominator, off_grid);
  off_grid = off_grid || inexact;
  if (units < db::kPlaneMin || units > db::kPlaneMax) {
    return std::nullopt;
  }
  return static_cast<db::Coord>(units);
}

MappedReport map_violations(const Report& report, const InternalScale& scale, const NetLocator* nets) {
  MappedReport out;
  Mapper{scale, nets, out}.map(report);
  return out;
}

db::Point center_of(const db::Rect& area) noexcept {
  return db::Point{static_cast<db::Coord>((std::int64_t{area.x0} + area.x1) / 2),
                   static_cast<db::Coord>((std::int64_t{area.y0} + area.y1) / 2)};
}

bool ViolationCursor::set_visible(std::string_view category, bool visible) {
  for (CategoryCount& c : report_.categories) {
    if (c.category == category) {
      c.visible = visible;
      return true;
    }
  }
  return false;
}

bool ViolationCursor::steppable(std::size_t index) const {
  const MappedViolation& m = report_.items[index];
  if (!m.area) {
    return false;
  }
  const auto it = std::find_if(report_.categories.begin(), report_.categories.end(),
                               [&](const CategoryCount& c) { return c.category == m.category; });
  return it == report_.categories.end() || it->visible;
}

std::optional<std::size_t> ViolationCursor::step(bool forward) {
  const std::size_t n = report_.items.size();
  if (n == 0) {
    return std::nullopt;
  }
  std::size_t at = current_.value_or(forward ? n - 1 : 0);
  for (std::size_t tried = 0; tried < n; ++tried) {
    at = forward ? (at + 1) % n : (at + n - 1) % n;
    if (steppable(at)) {
      current_ = at;
      return at;
    }
  }
  return std::nullopt;
}

std::optional<std::size_t> ViolationCursor::next() {
  return step(true);
}

std::optional<std::size_t> ViolationCursor::previous() {
  return step(false);
}

}  // namespace hefesto::digital::reports

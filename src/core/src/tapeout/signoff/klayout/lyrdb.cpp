// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `.lyrdb` reader (see hefesto/tapeout/signoff/klayout/klayout.hpp;
// design D8, Q-TAPEOUT-62, -63).
//
// Owner: KLAYOUT.

#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/signoff/klayout/klayout.hpp"
#include "hefesto/tapeout/signoff/xml/pull_reader.hpp"
#include "tapeout/signoff/klayout/codes.hpp"
#include "tapeout/signoff/model/decimal.hpp"
#include "tapeout/signoff/model/json_text.hpp"

namespace hefesto::tapeout::signoff {

namespace {

constexpr double kMaxCoordinate = 4.0e18;  // well inside int64

std::string_view trim(std::string_view text) noexcept {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    return {};
  }
  return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

// A category path as written in an item: `'M2.b'` or `'a'.'b'` (quoted
// names joined with '.'), or plain text.
std::string unquote_category(std::string_view text) {
  text = trim(text);
  if (!text.starts_with('\'')) {
    return std::string{text};
  }
  std::string out;
  bool quoted = false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (c == '\\' && quoted && i + 1 < text.size()) {
      out.push_back(text[++i]);
    } else if (c == '\'') {
      quoted = !quoted;
    } else {
      out.push_back(c);
    }
  }
  return out;
}

class GeometryParser {
 public:
  explicit GeometryParser(double dbu_um) : dbu_um_(dbu_um) {}

  // nullopt: not a geometric value (ignored); an error: a malformed value.
  diag::Outcome<std::optional<Geometry>> parse(std::string_view value) const {
    value = trim(value);
    const std::size_t colon = value.find(':');
    if (colon == std::string_view::npos) {
      return std::optional<Geometry>{};
    }
    const std::string_view kind = value.substr(0, colon);
    const std::string_view body = trim(value.substr(colon + 1));
    if (kind == "box") {
      return shape(body, GeometryKind::box, 2);
    }
    if (kind == "polygon") {
      return shape(body.substr(0, body.find(")/(") == std::string_view::npos ? body.size() : body.find(")/(") + 1),
                   GeometryKind::polygon, 0);
    }
    if (kind == "edge") {
      return shape(body, GeometryKind::edge, 2);
    }
    if (kind == "edge-pair") {
      return edge_pair(body);
    }
    if (kind == "path") {
      return path(body);
    }
    if (kind == "text") {
      return text(body);
    }
    return std::optional<Geometry>{};
  }

 private:
  diag::Outcome<std::int64_t> coordinate(std::string_view text) const {
    text = trim(text);
    const auto um = detail::parse_decimal(text);
    const double units = um ? *um / dbu_um_ : 0.0;
    if (!um || !std::isfinite(units) || std::fabs(units) > kMaxCoordinate) {
      return bad("coordinate '" + std::string{text} + "'");
    }
    return static_cast<std::int64_t>(std::round(units));  // half away from zero
  }

  diag::Outcome<Point> point(std::string_view text) const {
    const std::size_t comma = text.find(',');
    if (comma == std::string_view::npos) {
      return bad("point '" + std::string{text} + "'");
    }
    auto x = coordinate(text.substr(0, comma));
    auto y = coordinate(text.substr(comma + 1));
    if (!x.ok() || !y.ok()) {
      return x.ok() ? y.error() : x.error();
    }
    return Point{x.value(), y.value()};
  }

  // "(x,y;x,y;...)" -> points.
  diag::Outcome<std::vector<Point>> points(std::string_view text) const {
    text = trim(text);
    if (text.size() < 2 || text.front() != '(' || text.back() != ')') {
      return bad("point list '" + std::string{text.substr(0, 64)} + "'");
    }
    text = text.substr(1, text.size() - 2);
    std::vector<Point> out;
    while (!text.empty()) {
      const std::size_t semi = text.find(';');
      auto p = point(text.substr(0, semi));
      if (!p.ok()) {
        return p.error();
      }
      out.push_back(p.value());
      text = semi == std::string_view::npos ? std::string_view{} : text.substr(semi + 1);
    }
    return out;
  }

  diag::Outcome<std::optional<Geometry>> shape(std::string_view body, GeometryKind kind, std::size_t count) const {
    auto pts = points(body);
    if (!pts.ok()) {
      return pts.error();
    }
    if ((count != 0 && pts.value().size() != count) || pts.value().empty()) {
      return bad("number of points in '" + std::string{body.substr(0, 64)} + "'");
    }
    Geometry g;
    g.kind = kind;
    g.points = std::move(pts).value();
    if (kind == GeometryKind::box) {
      const Point a = g.points[0];
      const Point b = g.points[1];
      g.points = {Point{std::min(a.x, b.x), std::min(a.y, b.y)}, Point{std::max(a.x, b.x), std::max(a.y, b.y)}};
    }
    return std::optional<Geometry>{std::move(g)};
  }

  diag::Outcome<std::optional<Geometry>> edge_pair(std::string_view body) const {
    std::size_t split = body.find(")|(");
    split = split == std::string_view::npos ? body.find(")/(") : split;
    if (split == std::string_view::npos) {
      return bad("edge pair '" + std::string{body.substr(0, 64)} + "'");
    }
    auto first = shape(body.substr(0, split + 1), GeometryKind::edge, 2);
    auto second = shape(body.substr(split + 2), GeometryKind::edge, 2);
    if (!first.ok() || !second.ok()) {
      return first.ok() ? second.error() : first.error();
    }
    Geometry g;
    g.kind = GeometryKind::edge_pair;
    g.points = first.value()->points;
    g.points.insert(g.points.end(), second.value()->points.begin(), second.value()->points.end());
    return std::optional<Geometry>{std::move(g)};
  }

  diag::Outcome<std::optional<Geometry>> path(std::string_view body) const {
    const std::size_t close = body.find(')');
    if (close == std::string_view::npos) {
      return bad("path '" + std::string{body.substr(0, 64)} + "'");
    }
    auto g = shape(body.substr(0, close + 1), GeometryKind::path, 0);
    if (!g.ok()) {
      return g;
    }
    const std::size_t w = body.find("w=", close);
    if (w != std::string_view::npos) {
      const std::string_view rest = body.substr(w + 2);
      auto width = coordinate(rest.substr(0, rest.find(' ')));
      if (!width.ok()) {
        return width.error();
      }
      g.value()->width = width.value();
    }
    return g;
  }

  // "('label',r0 x,y)": the string and the displacement.
  diag::Outcome<std::optional<Geometry>> text(std::string_view body) const {
    const std::size_t open = body.find('\'');
    const std::size_t close = body.rfind('\'');
    const std::size_t space = body.rfind(' ');
    if (open == std::string_view::npos || close <= open || space == std::string_view::npos || space < close ||
        !body.ends_with(')')) {
      return bad("text '" + std::string{body.substr(0, 64)} + "'");
    }
    auto at = point(body.substr(space + 1, body.size() - space - 2));
    if (!at.ok()) {
      return at.error();
    }
    Geometry g;
    g.kind = GeometryKind::text;
    g.points = {at.value()};
    g.text = std::string{body.substr(open + 1, close - open - 1)};
    return std::optional<Geometry>{std::move(g)};
  }

  static diag::Diagnostic bad(std::string what) {
    return diag::make(klayout_codes::kMalformedValue, ".lyrdb item has a malformed " + std::move(what));
  }

  double dbu_um_;
};

// One `<item>` being read.
struct PendingItem {
  std::string category;
  std::string cell;
  std::optional<Geometry> geometry;
};

class LyrdbCollector {
 public:
  explicit LyrdbCollector(const LyrdbLimits& limits) : limits_(limits), geometry_(limits.database_unit_um) {}

  diag::Status on(const xml::Event& event) {
    switch (event.kind) {
      case xml::EventKind::start_element:
        return start(event.name);
      case xml::EventKind::end_element:
        return end();
      case xml::EventKind::text:
        text_ += event.text;
        break;
      case xml::EventKind::end_document:
        break;
    }
    return diag::Done{};
  }

  ReportDb take() { return std::move(report_); }

 private:
  [[nodiscard]] std::string_view parent() const noexcept {
    return path_.size() >= 2 ? std::string_view{path_[path_.size() - 2]} : std::string_view{};
  }

  diag::Status start(const std::string& name) {
    path_.push_back(name);
    text_.clear();
    if (name == "category" && parent() == "categories") {
      category_stack_.emplace_back();
    } else if (name == "item" && parent() == "items") {
      if (report_.markers.size() >= limits_.max_items) {
        return diag::make(klayout_codes::kTooManyItems,
                          ".lyrdb has more than " + std::to_string(limits_.max_items) + " items");
      }
      item_ = PendingItem{};
    }
    return diag::Done{};
  }

  diag::Status end() {
    const std::string name = path_.back();
    const std::string_view up = parent();
    auto status = element(name, up);
    path_.pop_back();
    text_.clear();
    return status;
  }

  diag::Status element(const std::string& name, std::string_view up) {
    if (name == "name" && up == "category" && !category_stack_.empty()) {
      return category_name();
    }
    if (name == "category" && up == "categories" && !category_stack_.empty()) {
      category_stack_.pop_back();
    } else if (name == "top-cell" && up == "report-database") {
      report_.top_cell = std::string{trim(text_)};
    } else if (name == "original-file" && up == "report-database") {
      report_.original_file = std::string{trim(text_)};
    } else if (item_ && up == "item") {
      item_field(name);
    } else if (item_ && name == "value" && up == "values") {
      return value();
    } else if (item_ && name == "item") {
      finish_item();
    }
    return diag::Done{};
  }

  diag::Status category_name() {
    category_stack_.back() = std::string{trim(text_)};
    std::string full;
    for (const auto& part : category_stack_) {
      full += (full.empty() ? "" : ".") + part;
    }
    if (report_.categories.size() >= limits_.max_categories) {
      return diag::make(klayout_codes::kTooManyCategories,
                        ".lyrdb has more than " + std::to_string(limits_.max_categories) + " categories");
    }
    report_.categories.push_back(std::move(full));
    return diag::Done{};
  }

  void item_field(const std::string& name) {
    if (name == "category") {
      item_->category = unquote_category(text_);
    } else if (name == "cell") {
      item_->cell = std::string{trim(text_)};
    }
  }

  diag::Status value() {
    auto g = geometry_.parse(text_);
    if (!g.ok()) {
      return g.error();
    }
    if (!item_->geometry && g.value()) {
      item_->geometry = std::move(g).value();
    }
    return diag::Done{};
  }

  void finish_item() {
    Marker marker;
    marker.rule = std::move(item_->category);
    marker.cell = std::move(item_->cell);
    if (item_->geometry) {
      marker.geometry = std::move(*item_->geometry);
    }
    report_.markers.push_back(std::move(marker));
    item_.reset();
  }

  LyrdbLimits limits_;
  GeometryParser geometry_;
  std::vector<std::string> path_;
  std::vector<std::string> category_stack_;
  std::string text_;
  std::optional<PendingItem> item_;
  ReportDb report_;
};

}  // namespace

diag::Outcome<ReportDb> parse_lyrdb(std::string_view text, const LyrdbLimits& limits) {
  if (text.size() > limits.max_bytes) {
    return diag::make(klayout_codes::kTooLarge, ".lyrdb is larger than " + std::to_string(limits.max_bytes) + " bytes");
  }
  xml::PullReader reader{text, xml::XmlLimits{limits.max_depth}};
  LyrdbCollector collector{limits};
  while (true) {
    auto event = reader.next();
    if (!event.ok()) {
      return event.error();
    }
    if (event.value().kind == xml::EventKind::end_document) {
      return collector.take();
    }
    if (auto s = collector.on(event.value()); !s.ok()) {
      return s.error();
    }
  }
}

diag::Outcome<ReportDb> read_lyrdb(gds::ByteSource& source, const LyrdbLimits& limits) {
  auto read = detail::read_capped(source, limits.max_bytes);
  if (!read.ok()) {
    return read.error();
  }
  if (read.value().over_cap) {
    return diag::make(klayout_codes::kTooLarge, ".lyrdb is larger than " + std::to_string(limits.max_bytes) + " bytes");
  }
  return parse_lyrdb(read.value().bytes, limits);
}

}  // namespace hefesto::tapeout::signoff

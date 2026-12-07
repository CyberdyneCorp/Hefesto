// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// KLayout report databases (digital-flow-results "KLayout report
// databases"; Q-DIGITAL-30 adapter). tapeout::signoff::read_lyrdb and its
// XML pull reader are still scaffold stubs on main, so, as Q-DIGITAL-30
// allows, this adapter carries a minimal reader: elements, attributes
// skipped, text with the five predefined entities and numeric references,
// CDATA, comments and the XML declaration; a DOCTYPE is refused (no
// entity expansion). It is replaced by read_lyrdb when that lands.
// Categories are read with their nesting (names joined with '.'), items
// with their cell, category (single quotes removed) and values: `box:`,
// `polygon:` (hull only), `edge:` and `edge-pair:` give a location,
// `text:` the description, other kinds are listed without a location.
// Limits as the tapeout-signoff-checklist reader (DIGITAL-RESULT-018).
//
// Owner: RESULTS.

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "digital/reports/text_util.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/reports/reports.hpp"

namespace hefesto::digital::reports {

namespace {

using detail::trim;

constexpr std::string_view kWhat = "KLayout report database";

// --- the minimal XML reader -------------------------------------------------------

enum class Token : std::uint8_t { start, end, empty, text, done, bad };

struct XmlEvent {
  Token token = Token::done;
  std::string name;  // start, end, empty
  std::string text;  // text (decoded)
};

void append_utf8(std::string& out, std::uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

// The value of one digit, or -1.
int digit_value(char c, bool hex) noexcept {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (!hex) {
    return -1;
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  return c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

bool valid_code_point(std::uint32_t cp) noexcept {
  return cp != 0 && cp <= 0x10FFFF && (cp < 0xD800 || cp > 0xDFFF);
}

// A numeric reference body ("#65", "#x41"); false when invalid.
bool numeric_reference(std::string_view body, std::string& out) {
  const bool hex = body.size() > 1 && (body[1] == 'x' || body[1] == 'X');
  const std::string_view digits = body.substr(hex ? 2 : 1);
  if (digits.empty() || digits.size() > 8) {
    return false;
  }
  std::uint32_t cp = 0;
  for (const char c : digits) {
    const int d = digit_value(c, hex);
    if (d < 0) {
      return false;
    }
    cp = cp * (hex ? 16U : 10U) + static_cast<std::uint32_t>(d);
  }
  if (!valid_code_point(cp)) {
    return false;
  }
  append_utf8(out, cp);
  return true;
}

bool entity(std::string_view body, std::string& out) {
  constexpr std::pair<std::string_view, char> kNamed[] = {
      {"lt", '<'}, {"gt", '>'}, {"amp", '&'}, {"quot", '"'}, {"apos", '\''}};
  for (const auto& [name, c] : kNamed) {
    if (body == name) {
      out.push_back(c);
      return true;
    }
  }
  return !body.empty() && body[0] == '#' && numeric_reference(body, out);
}

bool decode(std::string_view raw, std::string& out) {
  std::size_t pos = 0;
  while (pos < raw.size()) {
    const std::size_t amp = raw.find('&', pos);
    out.append(raw.substr(pos, amp == std::string_view::npos ? std::string_view::npos : amp - pos));
    if (amp == std::string_view::npos) {
      return true;
    }
    const std::size_t semi = raw.find(';', amp);
    if (semi == std::string_view::npos || !entity(raw.substr(amp + 1, semi - amp - 1), out)) {
      return false;
    }
    pos = semi + 1;
  }
  return true;
}

class Xml {
 public:
  explicit Xml(std::string_view text) noexcept : text_(text) {}

  XmlEvent next() {
    while (pos_ < text_.size()) {
      if (text_[pos_] != '<') {
        return text_event();
      }
      if (text_.substr(pos_).starts_with(kCdataOpen)) {
        return cdata_event();
      }
      if (auto skipped = skip_markup()) {
        if (*skipped) {
          continue;
        }
        return XmlEvent{Token::bad, {}, {}};
      }
      return tag();
    }
    return XmlEvent{};
  }

 private:
  XmlEvent text_event() {
    const std::size_t lt = text_.find('<', pos_);
    const std::string_view raw = text_.substr(pos_, lt == std::string_view::npos ? std::string_view::npos : lt - pos_);
    pos_ = lt == std::string_view::npos ? text_.size() : lt;
    XmlEvent e{Token::text, {}, {}};
    return decode(raw, e.text) ? e : XmlEvent{Token::bad, {}, {}};
  }

  static constexpr std::string_view kCdataOpen = "<![CDATA[";

  // A CDATA section: its content is text as written (no entity decoding).
  XmlEvent cdata_event() {
    const std::size_t begin = pos_ + kCdataOpen.size();
    const std::size_t end = text_.find("]]>", begin);
    if (end == std::string_view::npos) {
      return XmlEvent{Token::bad, {}, {}};
    }
    pos_ = end + 3;
    return XmlEvent{Token::text, {}, std::string{text_.substr(begin, end - begin)}};
  }

  // Comments and the declaration: true when skipped, false when malformed or
  // refused, nullopt for a tag. CDATA is read before (cdata_event).
  std::optional<bool> skip_markup() {
    const std::string_view rest = text_.substr(pos_);
    if (rest.starts_with("<!--")) {
      return skip_past("-->");
    }
    if (rest.starts_with("<?")) {
      return skip_past("?>");
    }
    if (rest.starts_with("<!")) {
      return false;  // DOCTYPE and other declarations: refused (no entity expansion)
    }
    return std::nullopt;
  }

  bool skip_past(std::string_view end) {
    const std::size_t at = text_.find(end, pos_);
    if (at == std::string_view::npos) {
      return false;
    }
    pos_ = at + end.size();
    return true;
  }

  XmlEvent tag() {
    const std::size_t gt = text_.find('>', pos_);
    if (gt == std::string_view::npos) {
      return XmlEvent{Token::bad, {}, {}};
    }
    std::string_view body = text_.substr(pos_ + 1, gt - pos_ - 1);
    pos_ = gt + 1;
    Token token = Token::start;
    if (!body.empty() && body.front() == '/') {
      token = Token::end;
      body.remove_prefix(1);
    } else if (!body.empty() && body.back() == '/') {
      token = Token::empty;
      body.remove_suffix(1);
    }
    const std::size_t name_end = body.find_first_of(" \t\r\n");
    const std::string_view name = body.substr(0, name_end);
    if (name.empty()) {
      return XmlEvent{Token::bad, {}, {}};
    }
    return XmlEvent{token, std::string{name}, {}};
  }

  std::string_view text_;
  std::size_t pos_ = 0;
};

// --- values ------------------------------------------------------------------------

// The points of "(x,y;x,y;...)" at the start of `text`; `text` advances past ')'.
bool point_list(std::string_view& text, std::vector<UmPoint>& out) {
  text = trim(text);
  if (text.empty() || text.front() != '(') {
    return false;
  }
  const std::size_t close = text.find(')');
  if (close == std::string_view::npos) {
    return false;
  }
  std::string_view inner = text.substr(1, close - 1);
  text.remove_prefix(close + 1);
  inner = inner.substr(0, inner.find('/'));  // polygon holes are not located
  while (!inner.empty()) {
    const std::size_t semi = inner.find(';');
    const std::string_view pair = inner.substr(0, semi);
    const std::size_t comma = pair.find(',');
    if (comma == std::string_view::npos) {
      return false;
    }
    const std::string_view x = trim(pair.substr(0, comma));
    const std::string_view y = trim(pair.substr(comma + 1));
    if (!detail::is_number(x) || !detail::is_number(y)) {
      return false;
    }
    out.push_back(UmPoint{std::string{x}, std::string{y}});
    inner = semi == std::string_view::npos ? std::string_view{} : inner.substr(semi + 1);
  }
  return true;
}

struct Located {
  Shape shape = Shape::none;
  std::vector<UmPoint> points;
};

// `edge-pair: (a;b)/(c;d)` or `(a;b)|(c;d)`.
bool edge_pair(std::string_view rest, Located& out) {
  if (!point_list(rest, out.points)) {
    return false;
  }
  rest = trim(rest);
  if (rest.empty() || (rest.front() != '/' && rest.front() != '|')) {
    return false;
  }
  rest.remove_prefix(1);
  return point_list(rest, out.points) && out.points.size() == 4;
}

std::optional<Located> geometry(std::string_view kind, std::string_view rest) {
  Located out;
  if (kind == "edge-pair") {
    out.shape = Shape::edge_pair;
    return edge_pair(rest, out) ? std::optional{out} : std::nullopt;
  }
  const std::pair<std::string_view, Shape> table[] = {
      {"box", Shape::box}, {"polygon", Shape::polygon}, {"edge", Shape::edge}};
  for (const auto& [name, shape] : table) {
    if (kind == name) {
      out.shape = shape;
      const bool ok = point_list(rest, out.points) && !out.points.empty();
      const bool sized = shape == Shape::polygon || out.points.size() == 2;
      return ok && sized ? std::optional{out} : std::nullopt;
    }
  }
  return std::nullopt;
}

std::string unquote(std::string_view text) {
  text = trim(text);
  if (text.size() >= 2 && text.front() == '\'' && text.back() == '\'') {
    text = text.substr(1, text.size() - 2);
  }
  return std::string{text};
}

// "'a'.'b'" -> "a.b"; "'met1.2'" -> "met1.2".
std::string category_path(std::string_view text) {
  text = trim(text);
  if (text.empty() || text.front() != '\'') {
    return std::string{text};
  }
  std::string out;
  std::size_t pos = 0;
  while (pos < text.size() && text[pos] == '\'') {
    const std::size_t close = text.find('\'', pos + 1);
    if (close == std::string_view::npos) {
      return std::string{text};
    }
    out += (out.empty() ? "" : ".") + std::string{text.substr(pos + 1, close - pos - 1)};
    pos = close + 1;
    if (pos < text.size() && text[pos] == '.') {
      ++pos;
    }
  }
  return pos == text.size() ? out : std::string{text};
}

// --- the database walk ---------------------------------------------------------------

struct Item {
  std::string category;
  std::string cell;
  std::vector<std::string> values;
};

class LyrdbWalk {
 public:
  LyrdbWalk(Report& report, const ResultLimits& limits) : report_(report), limits_(limits) {}

  // false to stop.
  bool event(const XmlEvent& e) {
    switch (e.token) {
      case Token::start:
        return start(e.name);
      case Token::empty:
        return start(e.name) && end();
      case Token::end:
        return end();
      case Token::text:
        text_ += e.text;
        return true;
      case Token::done:
      case Token::bad:
        return false;
    }
    return false;
  }

  [[nodiscard]] bool balanced() const noexcept { return stack_.empty(); }

 private:
  bool start(const std::string& name) {
    if (stack_.size() == limits_.lyrdb_depth) {
      return limit("depth", limits_.lyrdb_depth);
    }
    stack_.push_back(name);
    text_.clear();
    if (name == "category" && parent_is("categories")) {
      category_names_.emplace_back();
    } else if (name == "item" && parent_is("items")) {
      item_ = Item{};
    }
    return true;
  }

  bool end() {
    if (stack_.empty()) {
      return false;
    }
    const std::string name = stack_.back();
    const bool ok = close(name);  // before the pop: parent_is() looks one level up
    stack_.pop_back();
    text_.clear();
    return ok;
  }

  bool close(const std::string& name) {
    if (name == "top-cell" && parent_is("report-database")) {
      report_.cell = std::string{trim(text_)};
    } else if (name == "name" && parent_is("category") && !category_names_.empty()) {
      category_names_.back() = std::string{trim(text_)};
    } else if (name == "category" && parent_is("categories")) {
      return close_category();
    } else if (parent_is("item")) {
      item_field(name);
    } else if (name == "value" && parent_is("values")) {
      item_.values.push_back(std::string{trim(text_)});
    } else if (name == "item" && parent_is("items")) {
      return close_item();
    }
    return true;
  }

  void item_field(const std::string& name) {
    if (name == "category") {
      item_.category = category_path(text_);
    } else if (name == "cell") {
      item_.cell = std::string{trim(text_)};
    }
  }

  bool close_category() {
    if (report_.categories.size() == limits_.lyrdb_categories) {
      return limit("categories", limits_.lyrdb_categories);
    }
    std::string full;
    for (const std::string& part : category_names_) {
      full += (full.empty() ? "" : ".") + part;
    }
    report_.categories.push_back(std::move(full));
    category_names_.pop_back();
    return true;
  }

  bool close_item() {
    if (items_ == limits_.lyrdb_items) {
      return limit("items", limits_.lyrdb_items);
    }
    ++items_;
    std::string description;
    std::vector<Located> located;
    for (const std::string& value : item_.values) {
      add_value(value, description, located);
    }
    if (located.empty()) {
      located.emplace_back();
    }
    for (Located& where : located) {
      Violation v;
      v.category = item_.category;
      v.cell = item_.cell;
      v.description = description;
      v.shape = where.shape;
      v.points = std::move(where.points);
      report_.violations.push_back(std::move(v));
    }
    return true;
  }

  static void add_value(const std::string& value, std::string& description, std::vector<Located>& located) {
    const std::size_t colon = value.find(':');
    const std::string_view kind = trim(std::string_view{value}.substr(0, colon));
    const std::string_view rest = colon == std::string::npos ? std::string_view{} : std::string_view{value}.substr(colon + 1);
    if (kind == "text") {
      description += (description.empty() ? "" : "; ") + unquote(rest);
    } else if (auto where = geometry(kind, rest)) {
      located.push_back(std::move(*where));
    } else {
      description += (description.empty() ? "" : "; ") + value;
    }
  }

  [[nodiscard]] bool parent_is(std::string_view name) const noexcept {
    return stack_.size() >= 2 && stack_[stack_.size() - 2] == name;
  }

  bool limit(std::string_view name, std::size_t value) {
    report_.truncated = true;
    report_.diagnostics.push_back(detail::limit_reached(kWhat, name, value));
    return false;
  }

  Report& report_;
  const ResultLimits& limits_;
  std::vector<std::string> stack_;
  std::vector<std::string> category_names_;
  std::string text_;
  Item item_;
  std::size_t items_ = 0;
};

}  // namespace

Report read_klayout_report(std::string_view text, const ResultLimits& limits) {
  Report report;
  report.kind = ReportKind::klayout;
  if (text.size() > limits.lyrdb_bytes) {
    report.truncated = true;
    report.diagnostics.push_back(detail::limit_reached(kWhat, "bytes", limits.lyrdb_bytes));
    return report;
  }
  Xml xml{text};
  LyrdbWalk walk{report, limits};
  for (XmlEvent e = xml.next(); e.token != Token::done; e = xml.next()) {
    if (!walk.event(e)) {
      if (!report.truncated) {
        report.diagnostics.push_back(diag::make(
            codes::kMalformedReport, std::string{kWhat} + ": not well-formed XML; the items before it are kept."));
      }
      return report;
    }
  }
  if (!walk.balanced()) {
    report.diagnostics.push_back(
        diag::make(codes::kMalformedReport, std::string{kWhat} + ": the document ends inside an element."));
  }
  return report;
}

}  // namespace hefesto::digital::reports

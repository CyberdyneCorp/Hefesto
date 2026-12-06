// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The text report readers: drc.magic.rpt (Q-DIGITAL-4), the OpenROAD
// detailed-routing `.drc` and antenna.rpt (digital-flow-results "Magic DRC
// report", "OpenROAD routing DRC report", "Antenna report"; design D11).
// Native: no magic-compat branch (design D5).
//
// Owner: RESULTS.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <map>
#include <utility>

#include "digital/reports/text_util.hpp"
#include "hefesto/digital/reports/reports.hpp"

namespace hefesto::digital::reports {

namespace {

using detail::Lines;
using detail::trim;

constexpr std::string_view kMagicWhat = "drc.magic.rpt";
constexpr std::string_view kOpenRoadWhat = "OpenROAD routing DRC report";
constexpr std::string_view kAntennaWhat = "antenna.rpt";

// --- drc.magic.rpt -------------------------------------------------------------

bool is_split(std::string_view line) noexcept {
  const std::string_view t = trim(line);
  return t.size() == 40 && t.find_first_not_of('-') == std::string_view::npos;
}

bool is_ignorable(std::string_view line) noexcept {
  return trim(line).empty() || line.find("[INFO]") != std::string_view::npos;
}

// The `<layer>.<rule>` of a rule line ending in a parenthesized group, or "".
std::string rule_id(std::string_view rule) {
  const std::string_view t = trim(rule);
  if (t.empty() || t.back() != ')') {
    return {};
  }
  const std::size_t open = t.rfind('(');
  if (open == std::string_view::npos) {
    return {};
  }
  const std::string_view inner = t.substr(open + 1, t.size() - open - 2);
  const bool plain = !inner.empty() && inner.find_first_of(" \t()") == std::string_view::npos;
  return plain && inner.find('.') != std::string_view::npos ? std::string{inner} : std::string{};
}

// " 10.000um 20.000um 10.140um 21.000um" -> the four numbers.
bool parse_box(std::string_view line, std::array<std::string, 4>& out) {
  const auto words = detail::tokens(line);
  if (words.size() != 4) {
    return false;
  }
  for (std::size_t i = 0; i < 4; ++i) {
    std::string_view w = words[i];
    if (!w.ends_with("um")) {
      return false;
    }
    w.remove_suffix(2);
    if (!detail::is_decimal(w)) {
      return false;
    }
    out[i] = std::string{w};
  }
  return true;
}

class MagicDrcParser {
 public:
  MagicDrcParser(Report& report, const ResultLimits& limits) : report_(report), limits_(limits) {}

  // Returns false to stop (malformed line or limit).
  bool line(std::string_view text, std::size_t number) {
    switch (state_) {
      case State::cell:
        report_.cell = std::string{trim(text)};
        state_ = State::cell_split;
        return true;
      case State::cell_split:
        return expect_split(text, number, State::rule, "expected a line of 40 dashes after the cell line");
      case State::rule:
        return start_rule(text, number);
      case State::rule_split:
        return expect_split(text, number, State::boxes, "expected a line of 40 dashes after the rule line");
      case State::boxes:
        return box_or_end(text, number);
    }
    return true;
  }

  void finish(std::size_t last_line) {
    if (state_ == State::rule_split || state_ == State::boxes) {
      report_.diagnostics.push_back(detail::malformed(kMagicWhat, last_line, "the last rule block is not closed"));
    }
  }

 private:
  enum class State : std::uint8_t { cell, cell_split, rule, rule_split, boxes };

  bool expect_split(std::string_view text, std::size_t number, State next, std::string_view problem) {
    if (!is_split(text)) {
      return fail(number, problem);
    }
    state_ = next;
    return true;
  }

  bool start_rule(std::string_view text, std::size_t number) {
    if (is_split(text)) {
      return fail(number, "expected a rule line");
    }
    rule_ = std::string{trim(text)};
    id_ = rule_id(rule_);
    seen_.clear();
    state_ = State::rule_split;
    return true;
  }

  bool box_or_end(std::string_view text, std::size_t number) {
    if (is_split(text)) {
      state_ = State::rule;
      return true;
    }
    std::array<std::string, 4> box;
    if (!parse_box(text, box)) {
      return fail(number, "expected a box line \" <llx>um <lly>um <urx>um <ury>um\"");
    }
    if (boxes_ == limits_.magic_drc_boxes) {
      report_.truncated = true;
      report_.diagnostics.push_back(detail::limit_reached(kMagicWhat, "boxes", limits_.magic_drc_boxes));
      return false;
    }
    ++boxes_;
    add_box(std::move(box));
    return true;
  }

  void add_box(std::array<std::string, 4> box) {
    const auto [it, inserted] = seen_.try_emplace(box, report_.violations.size());
    if (!inserted) {
      ++report_.violations[it->second].multiplicity;
      return;
    }
    Violation v;
    v.category = id_.empty() ? rule_ : id_;
    v.description = rule_;
    v.cell = report_.cell;
    v.shape = Shape::box;
    v.points = {UmPoint{std::move(box[0]), std::move(box[1])}, UmPoint{std::move(box[2]), std::move(box[3])}};
    report_.violations.push_back(std::move(v));
  }

  bool fail(std::size_t number, std::string_view problem) {
    report_.diagnostics.push_back(detail::malformed(kMagicWhat, number, problem));
    return false;
  }

  Report& report_;
  const ResultLimits& limits_;
  State state_ = State::cell;
  std::string rule_;
  std::string id_;
  std::map<std::array<std::string, 4>, std::size_t> seen_;
  std::size_t boxes_ = 0;
};

// --- OpenROAD .drc --------------------------------------------------------------

// "(5.1, 7.2)" at the start of `text` -> the point; `text` advances past it.
bool parse_pair(std::string_view& text, UmPoint& out) {
  text = trim(text);
  if (text.empty() || text.front() != '(') {
    return false;
  }
  const std::size_t close = text.find(')');
  const std::size_t comma = text.find(',');
  if (close == std::string_view::npos || comma == std::string_view::npos || comma > close) {
    return false;
  }
  const std::string_view x = trim(text.substr(1, comma - 1));
  const std::string_view y = trim(text.substr(comma + 1, close - comma - 1));
  if (!detail::is_number(x) || !detail::is_number(y)) {
    return false;
  }
  out = UmPoint{std::string{x}, std::string{y}};
  text.remove_prefix(close + 1);
  return true;
}

// "bbox = (x1, y1) - (x2, y2) on Layer met2"
bool parse_bbox(std::string_view line, Violation& v) {
  constexpr std::string_view kHead = "bbox = ";
  constexpr std::string_view kLayer = "on Layer ";
  if (!line.starts_with(kHead)) {
    return false;
  }
  std::string_view rest = line.substr(kHead.size());
  UmPoint ll;
  UmPoint ur;
  if (!parse_pair(rest, ll)) {
    return false;
  }
  rest = trim(rest);
  if (rest.empty() || rest.front() != '-') {
    return false;
  }
  rest.remove_prefix(1);
  if (!parse_pair(rest, ur)) {
    return false;
  }
  rest = trim(rest);
  if (!rest.starts_with(kLayer) || trim(rest.substr(kLayer.size())).empty()) {
    return false;
  }
  v.layer = std::string{trim(rest.substr(kLayer.size()))};
  v.shape = Shape::box;
  v.points = {std::move(ll), std::move(ur)};
  return true;
}

// One trimmed, non-empty record line into `v`; false when it does not match.
bool record_line(std::size_t field, std::string_view line, Violation& v) {
  constexpr std::string_view kType = "violation type:";
  constexpr std::string_view kSrcs = "srcs:";
  if (field == 0) {
    if (!line.starts_with(kType)) {
      return false;
    }
    v.category = std::string{trim(line.substr(kType.size()))};
    return !v.category.empty();
  }
  if (field == 1) {
    if (!line.starts_with(kSrcs)) {
      return false;
    }
    v.description = std::string{trim(line.substr(kSrcs.size()))};
    return !v.description.empty();
  }
  return parse_bbox(line, v);
}

// --- antenna.rpt -----------------------------------------------------------------

struct AntennaFields {
  std::string net;
  std::string pin;
  std::string layer;
  std::string required;
  std::string partial;
};

// The whitespace-free token after `field` in `line` (optional spaces between), or nullopt.
std::optional<std::string_view> field_value(std::string_view line, std::string_view field) {
  const std::size_t at = line.find(field);
  if (at == std::string_view::npos) {
    return std::nullopt;
  }
  std::string_view rest = line.substr(at + field.size());
  while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) {
    rest.remove_prefix(1);
  }
  const std::size_t end = rest.find_first_of(" \t\r\n");
  const std::string_view token = rest.substr(0, end);
  return token.empty() ? std::nullopt : std::optional{token};
}

void track(std::string_view line, AntennaFields& f) {
  const std::pair<std::string_view, std::string*> table[] = {
      {"Net:", &f.net},
      {"Pin:", &f.pin},
      {"Layer:", &f.layer},
      {"Required ratio:", &f.required},
      {"Partial area ratio:", &f.partial},
  };
  for (const auto& [name, target] : table) {
    if (const auto value = field_value(line, name)) {
      *target = std::string{*value};
    }
  }
}

double number_or_zero(const std::string& text) {
  if (!detail::is_number(text)) {
    return 0.0;
  }
  return std::strtod(text.c_str(), nullptr);
}

Violation antenna_violation(const AntennaFields& f) {
  Violation v;
  v.category = "antenna";
  v.net = f.net;
  v.pin = f.pin;
  v.layer = f.layer;
  v.partial = number_or_zero(f.partial);
  v.required = number_or_zero(f.required);
  v.ratio = v.required != 0.0 ? v.partial / v.required : 0.0;
  if (!std::isfinite(v.ratio)) {
    v.ratio = 0.0;  // NaN would break the sort order (crafted input)
  }
  v.description = "net " + f.net + (f.pin.empty() ? "" : " pin " + f.pin) + " layer " + f.layer + ": partial " +
                  two_decimals(v.partial) + ", required " + two_decimals(v.required) + ", ratio " +
                  two_decimals(v.ratio);
  return v;
}

}  // namespace

std::string_view report_kind_name(ReportKind kind) noexcept {
  switch (kind) {
    case ReportKind::magic_drc:
      return "magic-drc";
    case ReportKind::openroad_drc:
      return "openroad-drc";
    case ReportKind::klayout:
      return "klayout";
    case ReportKind::antenna:
      return "antenna";
    case ReportKind::lvs:
      return "lvs";
  }
  return "magic-drc";
}

std::string two_decimals(double value) {
  std::array<char, 64> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "%.2f", value);
  return std::string{buffer.data()};
}

Report read_magic_drc(std::string_view text, const ResultLimits& limits) {
  Report report;
  report.kind = ReportKind::magic_drc;
  MagicDrcParser parser{report, limits};
  Lines lines{text};
  std::string_view line;
  bool stopped = false;
  while (lines.next(line)) {
    if (is_ignorable(line)) {
      continue;
    }
    if (!parser.line(line, lines.number())) {
      stopped = true;
      break;
    }
  }
  if (!stopped) {
    parser.finish(lines.number());
  }
  return report;
}

Report read_openroad_drc(std::string_view text, const ResultLimits& limits) {
  Report report;
  report.kind = ReportKind::openroad_drc;
  Lines lines{text};
  std::string_view raw;
  std::size_t field = 0;
  Violation current;
  while (lines.next(raw)) {
    const std::string_view line = trim(raw);
    if (line.empty()) {
      continue;
    }
    if (!record_line(field, line, current)) {
      report.diagnostics.push_back(detail::malformed(kOpenRoadWhat, lines.number(), "the record does not match"));
      return report;
    }
    if (++field < 3) {
      continue;
    }
    if (report.violations.size() == limits.openroad_drc_records) {
      report.truncated = true;
      report.diagnostics.push_back(detail::limit_reached(kOpenRoadWhat, "records", limits.openroad_drc_records));
      return report;
    }
    report.violations.push_back(std::exchange(current, Violation{}));
    field = 0;
  }
  if (field != 0) {
    report.diagnostics.push_back(detail::malformed(kOpenRoadWhat, lines.number(), "the last record is incomplete"));
  }
  return report;
}

Report read_antenna(std::string_view text, const ResultLimits& limits) {
  Report report;
  report.kind = ReportKind::antenna;
  AntennaFields fields;
  Lines lines{text};
  std::string_view line;
  while (lines.next(line)) {
    track(line, fields);
    if (line.find("VIOLATED") == std::string_view::npos) {
      continue;
    }
    if (report.violations.size() == limits.antenna_violations) {
      report.truncated = true;
      report.diagnostics.push_back(detail::limit_reached(kAntennaWhat, "violations", limits.antenna_violations));
      break;
    }
    report.violations.push_back(antenna_violation(fields));
  }
  std::stable_sort(report.violations.begin(), report.violations.end(),
                   [](const Violation& a, const Violation& b) { return a.ratio > b.ratio; });
  return report;
}

}  // namespace hefesto::digital::reports

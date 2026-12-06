// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `.meas` import: the mapping table of "Import of ngspice measure
// statements" (ngspice ref: src/frontend/com_measure2.c:51-57, 207-257).
// Owner: SIMMEAS (M9 R10, task 15.4). See import.hpp.

#include "hefesto/sim/meas/import.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <string_view>
#include <utility>

#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/meas/expr.hpp"

namespace hefesto::sim {

namespace {

// Words split at blanks and `=`; `'...'` and `{...}` stay one word.
class WordSplitter {
 public:
  void feed(char c) {
    if (close_ != 0) {
      word_.push_back(c);
      close_ = c == close_ ? 0 : close_;
    } else if (c == '\'' || c == '{') {
      close_ = c == '\'' ? '\'' : '}';
      word_.push_back(c);
    } else if (std::isspace(static_cast<unsigned char>(c)) != 0 || c == '=') {
      flush();
    } else {
      word_.push_back(c);
    }
  }
  std::vector<std::string> finish() {
    flush();
    return std::move(out_);
  }

 private:
  void flush() {
    if (!word_.empty()) {
      out_.push_back(std::move(word_));
      word_.clear();
    }
  }
  std::vector<std::string> out_;
  std::string word_;
  char close_ = 0;
};

std::vector<std::string> words_of(std::string_view line) {
  WordSplitter s;
  for (const char c : line) {
    s.feed(c);
  }
  return s.finish();
}

std::string upper(std::string_view s) {
  std::string out{s};
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return out;
}

class Statement {
 public:
  explicit Statement(std::vector<std::string> words) : w_(std::move(words)) {}

  [[nodiscard]] std::size_t size() const { return w_.size(); }
  [[nodiscard]] std::string key(std::size_t i) const { return i < w_.size() ? upper(w_[i]) : std::string{}; }
  [[nodiscard]] std::string word(std::size_t i) const { return i < w_.size() ? w_[i] : std::string{}; }
  [[nodiscard]] std::optional<double> number(std::size_t i) const {
    return i < w_.size() ? parse_spice_number(w_[i]) : std::nullopt;
  }

  // `VAL <level>` (TRIG/TARG) or `<level>` (WHEN), then RISE|FALL|CROSS
  // <k|LAST> and TD <t> in any order, up to the next section keyword.
  // Returns the index after the crossing, or nullopt.
  std::optional<std::size_t> crossing(std::size_t i, bool val_keyword, CrossSpec& c) const {
    if (val_keyword) {
      if (key(i) != "VAL") {
        return std::nullopt;
      }
      ++i;
    }
    const auto level = number(i);
    if (!level) {
      return std::nullopt;
    }
    c.level = *level;
    c.dir = 0;
    for (++i; i < w_.size(); i += 2) {
      const std::string k = key(i);
      if (is_section(k)) {
        break;
      }
      if (i + 1 >= w_.size() || !modifier(k, word(i + 1), c)) {
        return std::nullopt;
      }
    }
    return i;
  }

 private:
  static bool is_section(const std::string& k) { return k == "TRIG" || k == "TARG"; }

  bool modifier(const std::string& k, const std::string& value, CrossSpec& c) const {
    if (k == "TD") {
      c.td = parse_spice_number(value);
      return c.td.has_value();
    }
    if (k != "RISE" && k != "FALL" && k != "CROSS") {
      return false;
    }
    c.dir = k == "RISE" ? 1 : k == "FALL" ? -1 : 0;
    if (upper(value) == "LAST") {
      c.last = true;
      return true;
    }
    const auto n = parse_spice_number(value);
    if (!n || !(*n >= 1.0 && *n <= 1e9)) {
      return false;
    }
    c.k = static_cast<std::uint32_t>(*n);
    return true;
  }

  std::vector<std::string> w_;
};

bool window(const Statement& s, std::size_t i, Measurement& m) {
  for (; i < s.size(); i += 2) {
    const std::string k = s.key(i);
    const auto v = s.number(i + 1);
    if ((k != "FROM" && k != "TO") || !v) {
      return false;
    }
    (k == "FROM" ? m.from : m.to) = *v;
  }
  return true;
}

bool trig_targ(const Statement& s, Measurement& m) {
  m.kind = MeasKind::delay;
  m.trig.vector = ascii_lower(s.word(4));
  const auto after = s.crossing(5, true, m.trig);
  if (!after || s.key(*after) != "TARG") {
    return false;
  }
  m.targ.vector = ascii_lower(s.word(*after + 1));
  const auto end = s.crossing(*after + 2, true, m.targ);
  return end && *end == s.size();
}

bool find(const Statement& s, Measurement& m) {
  m.kind = MeasKind::value_at;
  m.vector = ascii_lower(s.word(4));
  if (s.key(5) == "AT") {
    m.at = s.number(6);
    return m.at && s.size() == 7;
  }
  if (s.key(5) != "WHEN") {
    return false;
  }
  CrossSpec c;
  c.vector = ascii_lower(s.word(6));
  const auto end = s.crossing(7, false, c);
  m.at_when = c;
  return end && *end == s.size();
}

bool when(const Statement& s, Measurement& m) {
  m.kind = MeasKind::when;
  m.vector = ascii_lower(s.word(4));
  const auto end = s.crossing(5, false, m.trig);
  return end && *end == s.size();
}

bool deriv(const Statement& s, Measurement& m) {
  m.kind = MeasKind::deriv_at;
  m.vector = ascii_lower(s.word(4));
  m.at = s.key(5) == "AT" ? s.number(6) : std::nullopt;  // DERIV ... WHEN is not supported
  return m.at && s.size() == 7;
}

bool param(const Statement& s, Measurement& m) {
  std::string e = s.word(4);
  if (s.size() != 5 || e.size() < 2 || e.front() != '\'' || e.back() != '\'') {
    return false;
  }
  m.kind = MeasKind::expression;
  m.expression = e.substr(1, e.size() - 2);
  return Expression::parse(m.expression).ok();
}

bool simple(const Statement& s, Measurement& m) {
  const auto kind = meas_kind(ascii_lower(s.key(3)));
  if (!kind) {
    return false;
  }
  m.kind = *kind;
  m.vector = ascii_lower(s.word(4));
  return !m.vector.empty() && window(s, 5, m);
}

bool map_form(const Statement& s, Measurement& m) {
  const std::string form = s.key(3);
  if (form == "TRIG") {
    return trig_targ(s, m);
  }
  if (form == "FIND") {
    return find(s, m);
  }
  if (form == "WHEN") {
    return when(s, m);
  }
  if (form == "DERIV") {
    return deriv(s, m);
  }
  if (form == "PARAM") {
    return param(s, m);
  }
  constexpr std::array<std::string_view, 8> kSimple{"MIN", "MAX", "MIN_AT", "MAX_AT", "AVG", "RMS", "PP", "INTEG"};
  return std::find(kSimple.begin(), kSimple.end(), form) != kSimple.end() && simple(s, m);
}

bool is_measure_word(const std::string& k, bool control) {
  return control ? (k == "MEAS" || k == "MEASURE") : (k == ".MEAS" || k == ".MEASURE");
}

// The logical lines (continuations joined) and whether each is in .control.
std::vector<std::pair<std::string, bool>> logical_lines(const std::vector<std::string>& deck) {
  std::vector<std::pair<std::string, bool>> out;
  bool control = false;
  for (const std::string& raw : deck) {
    const std::size_t start = raw.find_first_not_of(" \t");
    const std::string body = start == std::string::npos ? std::string{} : raw.substr(start);
    if (body.starts_with("+") && !out.empty()) {
      out.back().first += " " + body.substr(1);
      continue;
    }
    const std::string first = upper(body);
    if (first.starts_with(".CONTROL")) {
      control = true;
    } else if (first.starts_with(".ENDC")) {
      control = false;
    }
    out.emplace_back(body, control);
  }
  return out;
}

}  // namespace

MeasImport import_measure_statements(const std::vector<std::string>& deck_lines) {
  MeasImport out;
  std::size_t statements = 0;
  for (const auto& [line, control] : logical_lines(deck_lines)) {
    const Statement s{words_of(line)};
    if (s.size() < 3 || !is_measure_word(s.key(0), control)) {
      continue;
    }
    if (++statements > kMaxImportedStatements) {
      out.warnings.push_back(diag::make("SIM-MEAS-010", "more than " + std::to_string(kMaxImportedStatements) +
                                                            " measure statements; the rest are not imported"));
      break;
    }
    Measurement m;
    m.name = s.word(2);
    m.imported = true;
    m.plot = ascii_lower(s.word(1));
    const bool known_plot = m.plot == "tran" || m.plot == "ac" || m.plot == "dc" || m.plot == "op" || m.plot == "noise";
    if (!known_plot || !is_measurement_name(m.name) || s.size() < 4 || !map_form(s, m)) {
      out.warnings.push_back(
          diag::make("SIM-MEAS-005", "Measure " + m.name + ": form not supported; computed by ngspice only"));
      continue;
    }
    const auto same = std::find_if(out.measurements.begin(), out.measurements.end(), [&](const Measurement& x) {
      return ascii_lower(x.name) == ascii_lower(m.name);
    });
    if (same != out.measurements.end()) {
      *same = std::move(m);
    } else {
      out.measurements.push_back(std::move(m));
    }
  }
  return out;
}

std::vector<Measurement> merge_imported(const std::vector<Measurement>& current,
                                        const std::vector<Measurement>& imported) {
  std::vector<Measurement> out;
  for (const Measurement& m : current) {
    if (!m.imported) {
      out.push_back(m);
    }
  }
  const std::size_t users = out.size();
  for (const Measurement& m : imported) {
    const bool taken = std::any_of(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(users),
                                   [&](const Measurement& u) { return ascii_lower(u.name) == ascii_lower(m.name); });
    if (!taken) {
      out.push_back(m);
    }
  }
  return out;
}

}  // namespace hefesto::sim

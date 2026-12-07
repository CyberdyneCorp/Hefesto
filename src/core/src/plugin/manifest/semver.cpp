// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SemVer 2.0.0 and npm-subset ranges (plugin/manifest/semver.hpp).
// Owner: MANIFEST (m13-plugins design D3).

#include "hefesto/plugin/manifest/semver.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace hefesto::plugin::manifest {

namespace {

bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

bool is_ident_char(char c) noexcept {
  return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-';
}

bool all_digits(std::string_view s) noexcept {
  return !s.empty() && std::all_of(s.begin(), s.end(), is_digit);
}

// A numeric identifier: digits, no leading zero, fits in 64 bits.
std::optional<std::uint64_t> parse_number(std::string_view s) {
  if (!all_digits(s) || (s.size() > 1 && s.front() == '0')) {
    return std::nullopt;
  }
  std::uint64_t value = 0;
  constexpr auto kMax = std::numeric_limits<std::uint64_t>::max();
  for (const char c : s) {
    const auto digit = static_cast<std::uint64_t>(c - '0');
    if (value > (kMax - digit) / 10) {
      return std::nullopt;
    }
    value = value * 10 + digit;
  }
  return value;
}

std::vector<std::string_view> split(std::string_view text, char sep) {
  std::vector<std::string_view> parts;
  std::size_t start = 0;
  while (true) {
    const auto pos = text.find(sep, start);
    parts.push_back(text.substr(start, pos == std::string_view::npos ? std::string_view::npos : pos - start));
    if (pos == std::string_view::npos) {
      return parts;
    }
    start = pos + 1;
  }
}

bool valid_identifiers(std::string_view text, bool numeric_rule) {
  for (const std::string_view id : split(text, '.')) {
    if (id.empty() || !std::all_of(id.begin(), id.end(), is_ident_char)) {
      return false;
    }
    if (numeric_rule && all_digits(id) && id.size() > 1 && id.front() == '0') {
      return false;
    }
  }
  return true;
}

// Pre-release identifier precedence (SemVer section 11.4).
std::strong_ordering compare_identifier(std::string_view a, std::string_view b) {
  const bool an = all_digits(a);
  const bool bn = all_digits(b);
  if (an && bn) {
    if (a.size() != b.size()) {
      return a.size() <=> b.size();  // no leading zeros: longer is larger
    }
    return a.compare(b) <=> 0;
  }
  if (an != bn) {
    return an ? std::strong_ordering::less : std::strong_ordering::greater;
  }
  return a.compare(b) <=> 0;
}

std::strong_ordering compare_prerelease(const std::vector<std::string>& a, const std::vector<std::string>& b) {
  if (a.empty() || b.empty()) {
    return b.size() <=> a.size();  // a release is above any pre-release
  }
  const std::size_t n = std::min(a.size(), b.size());
  for (std::size_t i = 0; i < n; ++i) {
    if (const auto c = compare_identifier(a[i], b[i]); c != 0) {
      return c;
    }
  }
  return a.size() <=> b.size();
}

std::string_view trim(std::string_view s) {
  while (!s.empty() && s.front() == ' ') {
    s.remove_prefix(1);
  }
  while (!s.empty() && s.back() == ' ') {
    s.remove_suffix(1);
  }
  return s;
}

// The upper bound of `^v` / `~v`: the next version below which the range
// stays, as `<x.y.z-0` (so no pre-release of the next version matches).
SemVer upper_bound(const SemVer& v, bool caret) {
  SemVer up;
  if (caret && v.major == 0 && v.minor == 0) {
    up.patch = v.patch + 1;
  } else if (caret && v.major == 0) {
    up.minor = v.minor + 1;
  } else if (caret) {
    up.major = v.major + 1;
  } else {
    up.major = v.major;
    up.minor = v.minor + 1;
  }
  up.prerelease = {"0"};
  return up;
}

bool overflows_bound(const SemVer& v, bool caret) {
  constexpr auto kMax = std::numeric_limits<std::uint64_t>::max();
  if (caret && v.major == 0 && v.minor == 0) {
    return v.patch == kMax;
  }
  if (!caret || v.major == 0) {
    return v.minor == kMax;
  }
  return v.major == kMax;
}

struct OpPrefix {
  std::string_view text;
  Op op;
};

// Appends the comparators of one word (`^1.2.3`, `>=1.0.0`, `1.2.3`, `*`).
bool parse_word(std::string_view word, std::vector<Comparator>& out) {
  if (word == "*") {
    return true;
  }
  if (word.front() == '^' || word.front() == '~') {
    const bool caret = word.front() == '^';
    const auto v = SemVer::parse(word.substr(1));
    if (!v || overflows_bound(*v, caret)) {
      return false;
    }
    out.push_back({Op::ge, *v, true});
    out.push_back({Op::lt, upper_bound(*v, caret), false});
    return true;
  }
  static constexpr OpPrefix kOps[] = {{">=", Op::ge}, {"<=", Op::le}, {">", Op::gt}, {"<", Op::lt}, {"=", Op::eq}};
  Op op = Op::eq;
  for (const auto& p : kOps) {
    if (word.starts_with(p.text)) {
      op = p.op;
      word.remove_prefix(p.text.size());
      break;
    }
  }
  const auto v = SemVer::parse(word);
  if (!v) {
    return false;
  }
  out.push_back({op, *v, true});
  return true;
}

std::optional<std::vector<Comparator>> parse_set(std::string_view text) {
  std::vector<Comparator> set;
  std::size_t words = 0;
  for (const std::string_view word : split(trim(text), ' ')) {
    if (word.empty()) {
      continue;  // runs of spaces
    }
    if (++words > kMaxRangeComparators || !parse_word(word, set)) {
      return std::nullopt;
    }
  }
  if (words == 0) {
    return std::nullopt;
  }
  return set;
}

std::string_view op_text(Op op) {
  switch (op) {
    case Op::eq: return "";
    case Op::lt: return "<";
    case Op::le: return "<=";
    case Op::gt: return ">";
    case Op::ge: return ">=";
  }
  return "";
}

}  // namespace

std::optional<SemVer> SemVer::parse(std::string_view text) {
  if (text.empty() || text.size() > kMaxVersionText) {
    return std::nullopt;
  }
  SemVer v;
  if (const auto plus = text.find('+'); plus != std::string_view::npos) {
    const auto build = text.substr(plus + 1);
    if (build.empty() || !valid_identifiers(build, false)) {
      return std::nullopt;
    }
    v.build = std::string{build};
    text = text.substr(0, plus);
  }
  if (const auto dash = text.find('-'); dash != std::string_view::npos) {
    const auto pre = text.substr(dash + 1);
    if (pre.empty() || !valid_identifiers(pre, true)) {
      return std::nullopt;
    }
    for (const auto id : split(pre, '.')) {
      v.prerelease.emplace_back(id);
    }
    text = text.substr(0, dash);
  }
  const auto core = split(text, '.');
  if (core.size() != 3) {
    return std::nullopt;
  }
  const auto major = parse_number(core[0]);
  const auto minor = parse_number(core[1]);
  const auto patch = parse_number(core[2]);
  if (!major || !minor || !patch) {
    return std::nullopt;
  }
  v.major = *major;
  v.minor = *minor;
  v.patch = *patch;
  return v;
}

std::string SemVer::to_string() const {
  std::string text = std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
  for (std::size_t i = 0; i < prerelease.size(); ++i) {
    text += (i == 0 ? "-" : ".") + prerelease[i];
  }
  if (!build.empty()) {
    text += "+" + build;
  }
  return text;
}

std::strong_ordering operator<=>(const SemVer& a, const SemVer& b) {
  if (const auto c = a.major <=> b.major; c != 0) {
    return c;
  }
  if (const auto c = a.minor <=> b.minor; c != 0) {
    return c;
  }
  if (const auto c = a.patch <=> b.patch; c != 0) {
    return c;
  }
  return compare_prerelease(a.prerelease, b.prerelease);
}

bool Comparator::test(const SemVer& v) const {
  const auto c = v <=> version;
  switch (op) {
    case Op::eq: return c == 0;
    case Op::lt: return c < 0;
    case Op::le: return c <= 0;
    case Op::gt: return c > 0;
    case Op::ge: return c >= 0;
  }
  return false;
}

Range::Range() : sets_{{}} {}

std::optional<Range> Range::parse(std::string_view text) {
  if (text.size() > kMaxRangeText || trim(text).empty()) {
    return std::nullopt;
  }
  Range range;
  range.sets_.clear();
  std::size_t start = 0;
  while (true) {
    const auto pos = text.find("||", start);
    const auto part = text.substr(start, pos == std::string_view::npos ? std::string_view::npos : pos - start);
    auto set = parse_set(part);
    if (!set || range.sets_.size() == kMaxRangeSets) {
      return std::nullopt;
    }
    range.sets_.push_back(std::move(*set));
    if (pos == std::string_view::npos) {
      return range;
    }
    start = pos + 2;
  }
}

bool Range::contains(const SemVer& v) const {
  return std::any_of(sets_.begin(), sets_.end(), [&v](const std::vector<Comparator>& set) {
    const bool all = std::all_of(set.begin(), set.end(), [&v](const Comparator& c) { return c.test(v); });
    if (!all || !v.is_prerelease()) {
      return all;
    }
    return std::any_of(set.begin(), set.end(), [&v](const Comparator& c) {
      return c.explicit_bound && c.version.is_prerelease() && c.version.same_core(v);
    });
  });
}

std::optional<Range> Range::intersect(const Range& a, const Range& b) {
  if (a.sets_.size() * b.sets_.size() > kMaxIntersectionSets) {
    return std::nullopt;
  }
  Range out;
  out.sets_.clear();
  for (const auto& sa : a.sets_) {
    for (const auto& sb : b.sets_) {
      auto& set = out.sets_.emplace_back(sa);
      set.insert(set.end(), sb.begin(), sb.end());
    }
  }
  return out;
}

std::string Range::to_string() const {
  std::string text;
  for (std::size_t i = 0; i < sets_.size(); ++i) {
    if (i > 0) {
      text += " || ";
    }
    if (sets_[i].empty()) {
      text += "*";
    }
    for (std::size_t j = 0; j < sets_[i].size(); ++j) {
      text += (j > 0 ? " " : "") + std::string{op_text(sets_[i][j].op)} + sets_[i][j].version.to_string();
    }
  }
  return text;
}

}  // namespace hefesto::plugin::manifest

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: UPDATE.

#include "hefesto/ops/update/semver.hpp"

#include <algorithm>
#include <charconv>
#include <system_error>

namespace hefesto::ops::update {

namespace {

bool is_digits(std::string_view s) noexcept {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

bool is_identifier(std::string_view s) noexcept {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-';
  });
}

/// A numeric part without a leading zero ("0" itself is fine).
std::optional<std::uint64_t> number(std::string_view s) noexcept {
  if (!is_digits(s) || (s.size() > 1 && s.front() == '0')) {
    return std::nullopt;
  }
  std::uint64_t value = 0;
  const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
  if (error != std::errc{} || end != s.data() + s.size()) {
    return std::nullopt;
  }
  return value;
}

std::vector<std::string_view> split(std::string_view s, char separator) {
  std::vector<std::string_view> parts;
  std::size_t start = 0;
  while (true) {
    const auto end = s.find(separator, start);
    parts.push_back(s.substr(start, end - start));
    if (end == std::string_view::npos) {
      return parts;
    }
    start = end + 1;
  }
}

bool valid_prerelease(const std::vector<std::string_view>& ids) {
  return std::all_of(ids.begin(), ids.end(), [](std::string_view id) {
    return is_identifier(id) && (!is_digits(id) || id.size() == 1 || id.front() != '0');
  });
}

int three_way(std::string_view a, std::string_view b) {
  const int c = a.compare(b);
  return (c > 0) - (c < 0);
}

int compare_identifier(std::string_view a, std::string_view b) {
  const bool an = is_digits(a);
  const bool bn = is_digits(b);
  if (an != bn) {
    return an ? -1 : 1;  // numeric identifiers have lower precedence
  }
  if (an && a.size() != b.size()) {
    return a.size() < b.size() ? -1 : 1;  // no leading zeros: longer is larger
  }
  return three_way(a, b);
}

/// Part `i` of a dotted version (0 past its end); nullopt when not digits.
std::optional<std::uint64_t> dotted_part(const std::vector<std::string_view>& parts, std::size_t i) {
  if (i >= parts.size()) {
    return 0;
  }
  if (!is_digits(parts[i])) {
    return std::nullopt;
  }
  std::uint64_t value = 0;
  const auto* end = parts[i].data() + parts[i].size();
  const auto [ptr, ec] = std::from_chars(parts[i].data(), end, value);
  if (ec != std::errc{} || ptr != end) {
    return std::nullopt;  // too large for 64 bits: not comparable
  }
  return value;
}

/// SemVer 2.0.0 section 11.4: precedence of two non-empty pre-release lists.
int compare_prerelease(const std::vector<std::string>& a, const std::vector<std::string>& b) {
  const std::size_t n = std::min(a.size(), b.size());
  for (std::size_t i = 0; i < n; ++i) {
    if (const int c = compare_identifier(a[i], b[i]); c != 0) {
      return c;
    }
  }
  if (a.size() == b.size()) {
    return 0;
  }
  return a.size() < b.size() ? -1 : 1;
}

}  // namespace

std::optional<SemVer> parse_semver(std::string_view text) {
  SemVer v;
  if (const auto plus = text.find('+'); plus != std::string_view::npos) {
    const auto build = split(text.substr(plus + 1), '.');
    if (!std::all_of(build.begin(), build.end(), is_identifier)) {
      return std::nullopt;
    }
    v.build = std::string{text.substr(plus + 1)};
    text = text.substr(0, plus);
  }
  if (const auto dash = text.find('-'); dash != std::string_view::npos) {
    const auto pre = split(text.substr(dash + 1), '.');
    if (!valid_prerelease(pre)) {
      return std::nullopt;
    }
    v.prerelease.assign(pre.begin(), pre.end());
    text = text.substr(0, dash);
  }
  const auto core = split(text, '.');
  if (core.size() != 3) {
    return std::nullopt;
  }
  const auto major = number(core[0]);
  const auto minor = number(core[1]);
  const auto patch = number(core[2]);
  if (!major || !minor || !patch) {
    return std::nullopt;
  }
  v.major = *major;
  v.minor = *minor;
  v.patch = *patch;
  return v;
}

int compare(const SemVer& a, const SemVer& b) {
  for (const auto& [x, y] : {std::pair{a.major, b.major}, std::pair{a.minor, b.minor}, std::pair{a.patch, b.patch}}) {
    if (x != y) {
      return x < y ? -1 : 1;
    }
  }
  if (a.prerelease.empty() || b.prerelease.empty()) {
    return a.prerelease.empty() == b.prerelease.empty() ? 0 : (a.prerelease.empty() ? 1 : -1);
  }
  return compare_prerelease(a.prerelease, b.prerelease);
}

std::optional<int> compare_dotted(std::string_view a, std::string_view b) {
  const auto pa = split(a, '.');
  const auto pb = split(b, '.');
  const std::size_t n = std::max(pa.size(), pb.size());
  for (std::size_t i = 0; i < n; ++i) {
    const auto x = dotted_part(pa, i);
    const auto y = dotted_part(pb, i);
    if (!x || !y) {
      return std::nullopt;
    }
    if (*x != *y) {
      return *x < *y ? -1 : 1;
    }
  }
  return 0;
}

}  // namespace hefesto::ops::update

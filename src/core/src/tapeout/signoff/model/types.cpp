// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Name tables of the run model and Fingerprint (design D4, Q-TAPEOUT-54).
//
// Owner: MODEL.

#include "hefesto/tapeout/signoff/model/types.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <utility>

namespace hefesto::tapeout::signoff {

namespace {

constexpr std::array<std::string_view, 7> kResultNames = {"pass",           "fail",    "warning", "waived",
                                                          "not-applicable", "not-run", "external"};
constexpr std::array<std::string_view, 2> kSeverityNames = {"blocking", "warning"};
constexpr std::array<std::string_view, 6> kCategoryNames = {"structure", "geometry",      "drc",
                                                            "electrical", "manufacturing", "package"};
constexpr std::array<std::string_view, 3> kRunStateNames = {"running", "complete", "incomplete"};

template <typename Enum, std::size_t N>
std::optional<Enum> parse_name(const std::array<std::string_view, N>& names, std::string_view name) noexcept {
  for (std::size_t i = 0; i < N; ++i) {
    if (names[i] == name) {
      return static_cast<Enum>(i);
    }
  }
  return std::nullopt;
}

}  // namespace

std::string_view to_string(Result result) noexcept {
  return kResultNames.at(static_cast<std::size_t>(result));
}

std::string_view to_string(Severity severity) noexcept {
  return kSeverityNames.at(static_cast<std::size_t>(severity));
}

std::string_view to_string(Category category) noexcept {
  return kCategoryNames.at(static_cast<std::size_t>(category));
}

std::string_view to_string(RunState state) noexcept {
  return kRunStateNames.at(static_cast<std::size_t>(state));
}

std::optional<Result> parse_result(std::string_view name) noexcept {
  return parse_name<Result>(kResultNames, name);
}

std::optional<Severity> parse_severity(std::string_view name) noexcept {
  return parse_name<Severity>(kSeverityNames, name);
}

std::optional<Category> parse_category(std::string_view name) noexcept {
  return parse_name<Category>(kCategoryNames, name);
}

std::optional<RunState> parse_run_state(std::string_view name) noexcept {
  return parse_name<RunState>(kRunStateNames, name);
}

void Fingerprint::set(std::string name, std::string value) {
  const auto it = std::lower_bound(entries.begin(), entries.end(), name,
                                   [](const auto& entry, const std::string& key) { return entry.first < key; });
  if (it != entries.end() && it->first == name) {
    it->second = std::move(value);
    return;
  }
  entries.emplace(it, std::move(name), std::move(value));
}

std::optional<std::string_view> Fingerprint::get(std::string_view name) const noexcept {
  const auto it = std::lower_bound(entries.begin(), entries.end(), name,
                                   [](const auto& entry, std::string_view key) { return entry.first < key; });
  if (it != entries.end() && it->first == name) {
    return std::string_view{it->second};
  }
  return std::nullopt;
}

}  // namespace hefesto::tapeout::signoff

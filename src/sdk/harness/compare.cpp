// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// expect_layout_equal and expect_diagnostics comparisons. Owner: HARNESS.

#include "compare.hpp"

#include <algorithm>
#include <vector>

#include <nlohmann/json.hpp>

namespace hefesto::plugin_test {
namespace {

using Json = nlohmann::json;

constexpr std::string_view kEnd = "<end of file>";

// Splits on LF; a final line without LF is a line, a trailing LF adds none.
std::vector<std::string_view> lines_of(std::string_view text) {
  std::vector<std::string_view> lines;
  while (!text.empty()) {
    const auto lf = text.find('\n');
    lines.push_back(text.substr(0, lf));
    text = lf == std::string_view::npos ? std::string_view{} : text.substr(lf + 1);
  }
  return lines;
}

bool same_line(std::string_view a, std::string_view b) {
  constexpr std::string_view kStamp = "timestamp ";
  return a == b || (a.starts_with(kStamp) && b.starts_with(kStamp));
}

std::vector<Json> json_objects(std::string_view text) {
  std::vector<Json> objects;
  for (const auto line : lines_of(text)) {
    if (!line.starts_with('{')) {
      continue;
    }
    Json value = Json::parse(line, nullptr, false);
    if (value.is_object()) {
      objects.push_back(std::move(value));
    }
  }
  return objects;
}

std::optional<std::string> member_mismatch(const Json& golden, const Json& emitted, std::size_t index) {
  for (const auto& [key, value] : golden.items()) {
    if (!emitted.contains(key) || emitted.at(key) != value) {
      const std::string got = emitted.contains(key) ? emitted.at(key).dump() : std::string{"nothing"};
      return "diagnostic " + std::to_string(index + 1) + ": expected " + key + " " + value.dump() + ", got " + got +
             " in " + emitted.dump();
    }
  }
  return std::nullopt;
}

std::optional<std::string> golden_error(std::string_view golden) {
  std::size_t number = 0;
  for (const auto line : lines_of(golden)) {
    ++number;
    if (line.empty()) {
      continue;
    }
    if (!Json::parse(line, nullptr, false).is_object()) {
      return "golden line " + std::to_string(number) + " is not a JSON object";
    }
    if (!line.starts_with('{')) {  // json_objects reads only lines that start with '{'
      return "golden line " + std::to_string(number) + " must start with '{' (no indentation)";
    }
  }
  return std::nullopt;
}

}  // namespace

std::optional<LineDifference> first_layout_difference(std::string_view expected, std::string_view actual) {
  const auto want = lines_of(expected);
  const auto got = lines_of(actual);
  const std::size_t n = std::max(want.size(), got.size());
  for (std::size_t i = 0; i < n; ++i) {
    const std::string_view w = i < want.size() ? want[i] : kEnd;
    const std::string_view g = i < got.size() ? got[i] : kEnd;
    if (!same_line(w, g)) {
      return LineDifference{i + 1, std::string{w}, std::string{g}};
    }
  }
  if (expected.ends_with('\n') != actual.ends_with('\n')) {
    return LineDifference{n, "a final newline", "none"};
  }
  return std::nullopt;
}

std::string describe(const LineDifference& d) {
  return "line " + std::to_string(d.line) + ": expected `" + d.expected + "`, got `" + d.actual + "`";
}

std::optional<std::string> diagnostics_mismatch(std::string_view golden, std::string_view emitted) {
  if (auto error = golden_error(golden)) {
    return error;
  }
  const auto want = json_objects(golden);
  const auto got = json_objects(emitted);
  for (std::size_t i = 0; i < want.size() && i < got.size(); ++i) {
    if (auto mismatch = member_mismatch(want[i], got[i], i)) {
      return mismatch;
    }
  }
  if (want.size() != got.size()) {
    std::string text = "expected " + std::to_string(want.size()) + " diagnostics, got " + std::to_string(got.size());
    if (got.size() > want.size()) {
      text += "; the first extra one is " + got[want.size()].dump();
    }
    return text;
  }
  return std::nullopt;
}

bool emitted_code(std::string_view emitted, std::string_view code) {
  for (const auto& object : json_objects(emitted)) {
    if (object.contains("code") && object.at("code").is_string() && object.at("code").get<std::string>() == code) {
      return true;
    }
  }
  return false;
}

}  // namespace hefesto::plugin_test

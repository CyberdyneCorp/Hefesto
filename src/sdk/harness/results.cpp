// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Judging the assertion records of one test file. Owner: HARNESS.

#include "results.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <sstream>

#include "compare.hpp"

namespace hefesto::plugin_test {
namespace {

namespace fs = std::filesystem;
using Fields = std::vector<std::string>;

std::optional<std::string> read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

char unescaped(char c) {
  switch (c) {
    case 't':
      return '\t';
    case 'n':
      return '\n';
    case 'r':
      return '\r';
    default:
      return c;
  }
}

std::size_t offset(const std::string& text) {
  std::size_t value = 0;
  std::from_chars(text.data(), text.data() + text.size(), value);
  return value;
}

std::string_view slice(std::string_view text, const std::string& from, const std::string& to) {
  const std::size_t begin = std::min(offset(from), text.size());
  const std::size_t end = std::min(std::max(offset(to), begin), text.size());
  return text.substr(begin, end - begin);
}

std::string where_of(const Fields& f, std::string_view command) {
  std::string where = f.size() > 2 && !f[2].empty() ? f[2] + " " : std::string{"assertion " + f[1] + " "};
  return where + std::string{command};
}

// One record kind: the fields it needs (kind included) and its judge, which
// returns the failure message or nullopt for a pass.
struct Judge {
  std::size_t fields;
  std::string_view command;
  std::function<std::optional<std::string>(const Fields&, const fs::path&, std::string_view)> judge;
};

std::optional<std::string> judge_error(const Fields& f, const fs::path&, std::string_view diagnostics) {
  const std::string& code = f[3];
  const bool caught = f[6] == "1";
  if ((caught && f[7].find(code) != std::string::npos) || emitted_code(slice(diagnostics, f[4], f[5]), code)) {
    return std::nullopt;
  }
  const std::string got = caught ? "the error: " + f[7] : "no " + code + " diagnostic (result `" + f[7] + "`)";
  return "expected an error with " + code + ", got " + got;
}

std::optional<std::string> judge_layout(const Fields& f, const fs::path& work, std::string_view) {
  const auto saved = read_file(work / f[3]);
  const auto golden = read_file(work / f[4]);
  if (!golden) {
    return "golden file " + f[4] + " cannot be read";
  }
  if (!saved) {
    return "the saved layout " + f[3] + " cannot be read";
  }
  if (const auto difference = first_layout_difference(*golden, *saved)) {
    return "layout differs from " + f[4] + " at " + describe(*difference);
  }
  return std::nullopt;
}

std::optional<std::string> judge_diagnostics(const Fields& f, const fs::path& work, std::string_view diagnostics) {
  const auto golden = read_file(work / f[3]);
  if (!golden) {
    return "golden file " + f[3] + " cannot be read";
  }
  if (auto mismatch = diagnostics_mismatch(*golden, slice(diagnostics, f[4], f[5]))) {
    return "diagnostics differ from " + f[3] + ": " + *mismatch;
  }
  return std::nullopt;
}

const std::map<std::string, Judge, std::less<>>& judges() {
  static const std::map<std::string, Judge, std::less<>> table{
      {"pass", {4, "", [](const Fields&, const fs::path&, std::string_view) { return std::optional<std::string>{}; }}},
      {"fail", {5, "", [](const Fields& f, const fs::path&, std::string_view) { return std::optional{f[4]}; }}},
      {"error", {8, "expect_error", judge_error}},
      {"layout", {5, "expect_layout_equal", judge_layout}},
      {"diagnostics", {6, "expect_diagnostics", judge_diagnostics}},
  };
  return table;
}

void judge_one(const Fields& f, const fs::path& work, std::string_view diagnostics, FileResult& result) {
  const auto judge = judges().find(f[0]);
  if (judge == judges().end() || f.size() < judge->second.fields) {
    result.failures.push_back({"harness", "malformed assertion record: " + f[0]});
    return;
  }
  ++result.assertions;
  const std::string_view command = judge->second.command.empty() ? std::string_view{f[3]} : judge->second.command;
  if (auto message = judge->second.judge(f, work, diagnostics)) {
    result.failures.push_back({where_of(f, command), std::move(*message)});
  }
}

}  // namespace

std::vector<std::string> record_fields(std::string_view line) {
  std::vector<std::string> fields(1);
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (c == '\t') {
      fields.emplace_back();
    } else if (c == '\\' && i + 1 < line.size()) {
      fields.back() += unescaped(line[++i]);
    } else {
      fields.back() += c;
    }
  }
  return fields;
}

void judge_records(std::string_view records, const fs::path& work, std::string_view diagnostics, FileResult& result) {
  std::istringstream in{std::string{records}};
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty()) {
      continue;
    }
    const Fields fields = record_fields(line);
    if (fields[0] == "end") {
      result.completed = true;
      continue;
    }
    if (fields[0] == "stats") {
      continue;  // the fuzz loop's statistics (fuzz.cpp reads them)
    }
    judge_one(fields, work, diagnostics, result);
  }
}

}  // namespace hefesto::plugin_test

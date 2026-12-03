// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared helpers of META's tests: the ttsky-verilog-template info.yaml
// fixture (tests/data/tapeout/shuttle/meta/README.md) and line diffs.
//
// Owner: META.

#pragma once

#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::test::shuttle_meta {

inline std::string read_fixture(std::string_view relative) {
  std::ifstream in{std::string{HEFESTO_TEST_DATA_DIR} + "/" + std::string{relative}, std::ios::binary};
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

inline std::string template_info_yaml() {
  return read_fixture("ttsky-verilog-template/info.yaml");
}

inline std::vector<std::string> split_lines(std::string_view text) {
  std::vector<std::string> lines;
  std::size_t begin = 0;
  while (begin <= text.size()) {
    const std::size_t nl = text.find('\n', begin);
    if (nl == std::string_view::npos) {
      lines.emplace_back(text.substr(begin));
      break;
    }
    lines.emplace_back(text.substr(begin, nl - begin));
    begin = nl + 1;
  }
  return lines;
}

/// 1-based numbers of the lines that differ between two texts with the
/// same line count (a changed-in-place diff).
inline std::vector<std::size_t> changed_lines(std::string_view before, std::string_view after) {
  const auto a = split_lines(before);
  const auto b = split_lines(after);
  std::vector<std::size_t> changed;
  for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
    if (a[i] != b[i]) {
      changed.push_back(i + 1);
    }
  }
  return changed;
}

}  // namespace hefesto::test::shuttle_meta

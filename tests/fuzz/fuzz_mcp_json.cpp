// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the MCP JSON reader (capability agent-mcp-server
// "MCP input limits"; m11-agent-mcp-server design D6, D17): messages read
// under the default limits and under small ones; an accepted value is
// written on one line, which must read again to the same text and contain
// no raw line break.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/mcp/json/json.hpp"

namespace {

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

void round_trip(std::string_view text, const hefesto::mcp::JsonLimits& limits) {
  const auto parsed = hefesto::mcp::parse_json(text, limits);
  if (!parsed.ok()) {
    require(!parsed.error().code.empty());
    return;
  }
  const std::string line = hefesto::mcp::write_json_line(parsed.value());
  require(!line.empty() && line.back() == '\n');
  require(line.find('\n') == line.size() - 1);
  require(line.find('\r') == std::string::npos);
  require(line.find("\xE2\x80\xA8") == std::string::npos && line.find("\xE2\x80\xA9") == std::string::npos);
  hefesto::mcp::JsonLimits wide;
  wide.max_message = line.size();
  const auto again = hefesto::mcp::parse_json(std::string_view{line}.substr(0, line.size() - 1), wide);
  require(again.ok());
  require(hefesto::mcp::write_json(again.value()) == line.substr(0, line.size() - 1));
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto [mode, text] = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  round_trip(text, hefesto::mcp::JsonLimits{});
  hefesto::mcp::JsonLimits small;
  small.max_depth = 1 + mode % 8U;
  small.max_string = 4 + mode % 16U;
  small.max_array = 1 + mode % 6U;
  small.max_members = 1 + mode % 4U;
  round_trip(text, small);
  return 0;
}

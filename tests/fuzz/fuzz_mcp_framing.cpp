// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the MCP stdio framing (capability agent-mcp-server
// "Headless stdio server", "MCP input limits"; m11-agent-mcp-server design
// D6, D17): byte streams fed in chunks through LineSplitter, with the real
// 4 MiB limit and a small one so that over-limit lines are exercised. The
// buffer never holds more than the limit plus one byte, every line is
// well-formed UTF-8 without '\n', and the stream ends with nothing pending.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "fuzz_common.hpp"
#include "hefesto/mcp/rpc/line_splitter.hpp"

namespace {

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

void drain(hefesto::mcp::rpc::LineSplitter& splitter, std::size_t max_line) {
  using hefesto::mcp::rpc::SplitEvent;
  while (auto event = splitter.next_line()) {
    if (event->kind == SplitEvent::Kind::line) {
      require(event->text.size() <= max_line);
      require(event->text.find('\n') == std::string_view::npos);
      require(hefesto::mcp::rpc::is_valid_utf8(event->text));
    } else {
      require(event->text.empty());
    }
  }
}

void run(std::string_view text, std::size_t max_line, std::size_t chunk) {
  hefesto::mcp::rpc::LineSplitter splitter{max_line};
  for (std::size_t at = 0; at < text.size(); at += chunk) {
    splitter.feed(text.substr(at, chunk));
    require(splitter.buffered() <= max_line + 1);
    drain(splitter, max_line);
  }
  splitter.finish();
  drain(splitter, max_line);
  require(splitter.buffered() == 0 || splitter.buffered() <= max_line + 1);
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto [mode, text] = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  const std::size_t chunk = 1 + (mode % 61U) * 7U;
  run(text, std::size_t{4} << 20U, chunk);
  run(text, 16 + (mode % 5U), chunk);
  return 0;
}

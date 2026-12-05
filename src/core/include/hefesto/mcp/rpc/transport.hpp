// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The transport of one MCP connection (design D4): the core declares it;
// the CLI implements standard input and output, the desktop endpoint a Unix
// socket connection. MemoryTransport is the in-memory transport of the tests
// and fuzz targets.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#pragma once

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::mcp::rpc {

class Transport {
 public:
  Transport() = default;
  Transport(const Transport&) = delete;
  Transport& operator=(const Transport&) = delete;
  virtual ~Transport() = default;

  /// The next chunk of bytes read from the peer (any size, not split at
  /// lines); nullopt at end of input. Blocks until bytes arrive.
  [[nodiscard]] virtual std::optional<std::string> read_chunk() = 0;
  /// Writes one complete message line (with its '\n'). The server
  /// serializes the calls; an implementation writes the whole line.
  virtual void write_line(std::string_view line) = 0;
};

/// A transport over in-memory queues: the test pushes input chunks (or
/// closes the input) and reads the lines the server wrote. Thread-safe;
/// read_chunk blocks until input is pushed or closed.
class MemoryTransport final : public Transport {
 public:
  void push_input(std::string bytes);
  void close_input();

  [[nodiscard]] std::optional<std::string> read_chunk() override;
  void write_line(std::string_view line) override;

  /// Every line written so far (each with its '\n').
  [[nodiscard]] std::vector<std::string> written() const;
  /// Waits until at least `count` lines were written (false on timeout).
  [[nodiscard]] bool wait_for_lines(std::size_t count, std::chrono::milliseconds timeout) const;

 private:
  mutable std::mutex mutex_;
  mutable std::condition_variable changed_;
  std::deque<std::string> input_;
  bool closed_ = false;
  std::vector<std::string> output_;
};

}  // namespace hefesto::mcp::rpc

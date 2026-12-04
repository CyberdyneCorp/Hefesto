// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// MemoryTransport: the in-memory transport of the tests and fuzz targets.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "hefesto/mcp/rpc/transport.hpp"

#include <chrono>

namespace hefesto::mcp::rpc {

void MemoryTransport::push_input(std::string bytes) {
  {
    const std::lock_guard lock{mutex_};
    input_.push_back(std::move(bytes));
  }
  changed_.notify_all();
}

void MemoryTransport::close_input() {
  {
    const std::lock_guard lock{mutex_};
    closed_ = true;
  }
  changed_.notify_all();
}

std::optional<std::string> MemoryTransport::read_chunk() {
  std::unique_lock lock{mutex_};
  changed_.wait(lock, [this] { return !input_.empty() || closed_; });
  if (input_.empty()) {
    return std::nullopt;
  }
  std::string chunk = std::move(input_.front());
  input_.pop_front();
  return chunk;
}

void MemoryTransport::write_line(std::string_view line) {
  {
    const std::lock_guard lock{mutex_};
    output_.emplace_back(line);
  }
  changed_.notify_all();
}

std::vector<std::string> MemoryTransport::written() const {
  const std::lock_guard lock{mutex_};
  return output_;
}

bool MemoryTransport::wait_for_lines(std::size_t count, std::chrono::milliseconds timeout) const {
  std::unique_lock lock{mutex_};
  return changed_.wait_for(lock, timeout, [&] { return output_.size() >= count; });
}

}  // namespace hefesto::mcp::rpc

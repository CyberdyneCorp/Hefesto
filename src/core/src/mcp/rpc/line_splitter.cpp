// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// LineSplitter and the UTF-8 check (design D6). An over-limit line is never
// buffered beyond the limit: once it passes the limit the bytes up to its
// newline are dropped as they arrive.
//
// Owner: PROTO (m11-agent-mcp-server design D3).

#include "hefesto/mcp/rpc/line_splitter.hpp"

#include <algorithm>

namespace hefesto::mcp::rpc {

namespace {

// The length of the UTF-8 sequence with lead byte `lead` and the range its
// second byte must be in; length 0 for a byte that cannot lead.
struct Lead {
  std::size_t length = 0;
  unsigned char min_second = 0x80;
  unsigned char max_second = 0xBF;
};

Lead classify(unsigned char lead) noexcept {
  if (lead >= 0xC2 && lead <= 0xDF) {
    return {2, 0x80, 0xBF};
  }
  if (lead >= 0xE0 && lead <= 0xEF) {
    return {3, static_cast<unsigned char>(lead == 0xE0 ? 0xA0 : 0x80),
            static_cast<unsigned char>(lead == 0xED ? 0x9F : 0xBF)};
  }
  if (lead >= 0xF0 && lead <= 0xF4) {
    return {4, static_cast<unsigned char>(lead == 0xF0 ? 0x90 : 0x80),
            static_cast<unsigned char>(lead == 0xF4 ? 0x8F : 0xBF)};
  }
  return {};
}

bool continuation_ok(std::string_view text, std::size_t i, const Lead& lead) noexcept {
  if (i + lead.length > text.size()) {
    return false;
  }
  const auto second = static_cast<unsigned char>(text[i + 1]);
  if (second < lead.min_second || second > lead.max_second) {
    return false;
  }
  for (std::size_t k = 2; k < lead.length; ++k) {
    const auto c = static_cast<unsigned char>(text[i + k]);
    if (c < 0x80 || c > 0xBF) {
      return false;
    }
  }
  return true;
}

}  // namespace

std::size_t utf8_sequence_length(std::string_view text, std::size_t at) noexcept {
  const auto c = static_cast<unsigned char>(text[at]);
  if (c < 0x80) {
    return 1;
  }
  const Lead lead = classify(c);
  return lead.length != 0 && continuation_ok(text, at, lead) ? lead.length : 0;
}

bool is_valid_utf8(std::string_view text) noexcept {
  std::size_t i = 0;
  while (i < text.size()) {
    const std::size_t n = utf8_sequence_length(text, i);
    if (n == 0) {
      return false;
    }
    i += n;
  }
  return true;
}

void LineSplitter::end_line() {
  if (discarding_) {
    discarding_ = false;
    ready_.push_back(SplitEvent{SplitEvent::Kind::too_long, {}});
    return;
  }
  if (!partial_.empty() && partial_.back() == '\r') {
    partial_.pop_back();
  }
  if (!is_valid_utf8(partial_)) {
    partial_.clear();
    ready_.push_back(SplitEvent{SplitEvent::Kind::invalid_utf8, {}});
    return;
  }
  ready_.push_back(SplitEvent{SplitEvent::Kind::line, std::move(partial_)});
  partial_.clear();
}

void LineSplitter::feed(std::string_view bytes) {
  while (!bytes.empty()) {
    const std::size_t newline = bytes.find('\n');
    const std::string_view piece = bytes.substr(0, newline);
    if (!discarding_) {
      // A '\r' that ends the line is not part of its length.
      const std::size_t room = max_line_ + 1 - std::min(partial_.size(), max_line_ + 1);
      if (piece.size() > room) {
        partial_.clear();
        partial_.shrink_to_fit();
        discarding_ = true;
      } else {
        partial_.append(piece);
        if (partial_.size() > max_line_ && !(partial_.size() == max_line_ + 1 && partial_.back() == '\r')) {
          partial_.clear();
          partial_.shrink_to_fit();
          discarding_ = true;
        }
      }
    }
    if (newline == std::string_view::npos) {
      return;
    }
    end_line();
    bytes.remove_prefix(newline + 1);
  }
}

void LineSplitter::finish() {
  if (discarding_ || !partial_.empty()) {
    end_line();
  }
}

std::optional<SplitEvent> LineSplitter::next_line() {
  if (ready_.empty()) {
    return std::nullopt;
  }
  SplitEvent event = std::move(ready_.front());
  ready_.pop_front();
  return event;
}

}  // namespace hefesto::mcp::rpc

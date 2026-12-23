// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SIMD.

#include "ipc/frame_io.hpp"

#include <sys/uio.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>

namespace hefesto::simd {

namespace {

bool read_exact(int fd, std::byte* data, std::size_t size) {
  while (size > 0) {
    const ssize_t n = ::read(fd, data, size);
    if (n > 0) {
      data += n;
      size -= static_cast<std::size_t>(n);
    } else if (n == 0 || errno != EINTR) {
      return false;
    }
  }
  return true;
}

// The held frames, a frame's length prefix and its body parts.
constexpr std::size_t kMaxIovecs = FrameWriter::kMaxParts + 2;

// Writes every piece in order with writev (at most kMaxIovecs), continuing
// after a short write.
bool write_all_v(int fd, std::span<const std::span<const std::byte>> pieces) {
  std::array<iovec, kMaxIovecs> parts{};
  const std::size_t count = std::min(pieces.size(), kMaxIovecs);
  for (std::size_t i = 0; i < count; ++i) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): writev does not write
    parts[i] = iovec{const_cast<std::byte*>(pieces[i].data()), pieces[i].size()};
  }
  std::size_t first = 0;
  while (first < count) {
    const ssize_t n = ::writev(fd, &parts[first], static_cast<int>(count - first));
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      return false;
    }
    auto left = static_cast<std::size_t>(n);
    while (first < count && left >= parts[first].iov_len) {
      left -= parts[first].iov_len;
      ++first;
    }
    if (first < count) {
      parts[first].iov_base = static_cast<std::byte*>(parts[first].iov_base) + left;
      parts[first].iov_len -= left;
    }
  }
  return true;
}

}  // namespace

bool FrameWriter::write(const sim::frames::Message& message) {
  return write_body(sim::frames::encode(message));
}

bool FrameWriter::write_body(std::span<const std::byte> body) {
  const std::array<std::span<const std::byte>, 1> parts{body};
  return write_parts(parts);
}

namespace {

using Prefix = std::array<std::byte, 4>;

std::size_t body_size(std::span<const std::span<const std::byte>> parts) {
  std::size_t total = 0;
  for (const auto& part : parts) {
    total += part.size();
  }
  return total;
}

// The little-endian body length (frames.hpp).
Prefix length_prefix(std::size_t total) {
  Prefix prefix{};
  const auto size = static_cast<std::uint32_t>(total);
  for (std::size_t i = 0; i < prefix.size(); ++i) {
    prefix[i] = static_cast<std::byte>((size >> (8U * i)) & 0xFFU);
  }
  return prefix;
}

}  // namespace

bool FrameWriter::write_parts(std::span<const std::span<const std::byte>> parts) {
  if (parts.size() > kMaxParts) {
    return false;
  }
  const Prefix prefix = length_prefix(body_size(parts));
  std::array<std::span<const std::byte>, kMaxIovecs - 1> all{};
  all[0] = prefix;
  std::copy(parts.begin(), parts.end(), all.begin() + 1);
  std::lock_guard lock{mutex_};
  return write_locked(std::span{all}.first(parts.size() + 1));
}

bool FrameWriter::write_framed(std::span<const std::byte> frames) {
  const std::array<std::span<const std::byte>, 1> all{frames};
  std::lock_guard lock{mutex_};
  return write_locked(all);
}

bool FrameWriter::write_locked(std::span<const std::span<const std::byte>> pieces) {
  std::array<std::span<const std::byte>, kMaxIovecs> all{};
  std::size_t count = 0;
  if (!held_.empty()) {
    all[count++] = held_;
  }
  for (const auto& piece : pieces.first(std::min(pieces.size(), all.size() - count))) {
    all[count++] = piece;
  }
  const bool ok = write_all_v(fd_, std::span{all}.first(count));
  held_.clear();  // written, or the core has gone
  return ok;
}

bool FrameWriter::hold(const sim::frames::Message& message) {
  return hold(sim::frames::encode(message));
}

bool FrameWriter::hold(std::span<const std::byte> body) {
  const Prefix prefix = length_prefix(body.size());
  std::lock_guard lock{mutex_};
  held_.insert(held_.end(), prefix.begin(), prefix.end());
  held_.insert(held_.end(), body.begin(), body.end());
  return held_.size() < kHeldBytes || write_locked({});
}

bool FrameWriter::flush() {
  std::lock_guard lock{mutex_};
  return held_.empty() || write_locked({});
}

bool FrameWriter::try_flush() {
  std::unique_lock lock{mutex_, std::try_to_lock};
  return !lock.owns_lock() || held_.empty() || write_locked({});
}

std::size_t FrameWriter::held() const {
  std::lock_guard lock{mutex_};
  return held_.size();
}

FrameBatch::FrameBatch(FrameWriter& out, std::size_t capacity) : out_(out), capacity_(capacity) {}

bool FrameBatch::add(std::span<const std::span<const std::byte>> parts) {
  if (parts.size() > FrameWriter::kMaxParts) {
    return false;
  }
  const std::size_t total = body_size(parts);
  const std::size_t framed = sizeof(Prefix) + total;
  if (buffer_.size() + framed > capacity_ && !flush()) {
    return false;
  }
  if (framed > capacity_) {
    return out_.write_parts(parts);  // too large to gather: on its own
  }
  if (buffer_.capacity() < capacity_) {
    buffer_.reserve(capacity_);  // once; reused by every later frame
  }
  const Prefix prefix = length_prefix(total);
  buffer_.insert(buffer_.end(), prefix.begin(), prefix.end());
  for (const auto& part : parts) {
    buffer_.insert(buffer_.end(), part.begin(), part.end());
  }
  return true;
}

bool FrameBatch::flush() {
  if (buffer_.empty()) {
    return true;
  }
  const bool ok = out_.write_framed(buffer_);
  buffer_.clear();
  return ok;
}

ReadResult read_frame(int fd, std::vector<std::byte>& body, std::string& detail, std::uint32_t limit) {
  std::array<std::byte, 4> prefix{};
  if (!read_exact(fd, prefix.data(), prefix.size())) {
    return ReadResult::end;
  }
  const auto [size, error] = sim::frames::parse_length(prefix, limit);
  if (error != sim::frames::Error::none) {
    detail = std::string{sim::frames::error_name(error)} + " frame length " + std::to_string(size);
    return ReadResult::error;
  }
  body.resize(size);
  return read_exact(fd, body.data(), body.size()) ? ReadResult::frame : ReadResult::end;
}

}  // namespace hefesto::simd

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SIMD.

#include "ipc/frame_io.hpp"

#include <sys/uio.h>
#include <unistd.h>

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

// Writes `head` then `body` with writev, continuing after a short write.
bool write_all_v(int fd, std::span<const std::byte> head, std::span<const std::byte> body) {
  std::array<iovec, 2> parts{};
  parts[0] = iovec{const_cast<std::byte*>(head.data()), head.size()};  // NOLINT(cppcoreguidelines-pro-type-const-cast): writev does not write
  parts[1] = iovec{const_cast<std::byte*>(body.data()), body.size()};  // NOLINT(cppcoreguidelines-pro-type-const-cast)
  std::size_t first = 0;
  while (first < parts.size()) {
    const ssize_t n = ::writev(fd, &parts[first], static_cast<int>(parts.size() - first));
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      return false;
    }
    auto left = static_cast<std::size_t>(n);
    while (first < parts.size() && left >= parts[first].iov_len) {
      left -= parts[first].iov_len;
      ++first;
    }
    if (first < parts.size()) {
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
  std::array<std::byte, 4> prefix{};  // the little-endian body length (frames.hpp)
  const auto size = static_cast<std::uint32_t>(body.size());
  for (std::size_t i = 0; i < prefix.size(); ++i) {
    prefix[i] = static_cast<std::byte>((size >> (8U * i)) & 0xFFU);
  }
  std::lock_guard lock{mutex_};
  return write_all_v(fd_, prefix, body);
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

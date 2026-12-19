// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SHA-256 per FIPS 180-4, section 6.2.

#include "hefesto/pdk/sha256.hpp"

#include <algorithm>
#include <fstream>
#include <vector>

#include "hefesto/diag/codes.hpp"
#include "sha256_blocks.hpp"

namespace hefesto::pdk {

Sha256::Sha256() noexcept
    : state_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19} {}

void Sha256::compress(const std::uint8_t* block) noexcept {
  detail::sha256_blocks(state_, block, 1);
}

void Sha256::update(std::string_view data) noexcept {
  total_bytes_ += data.size();
  const auto* bytes = reinterpret_cast<const std::uint8_t*>(data.data());  // NOLINT(*-reinterpret-cast)
  std::size_t offset = 0;
  if (buffered_ > 0) {
    offset = std::min(buffer_.size() - buffered_, data.size());
    std::copy_n(bytes, offset, buffer_.begin() + static_cast<std::ptrdiff_t>(buffered_));
    buffered_ += offset;
    if (buffered_ < buffer_.size()) {
      return;
    }
    compress(buffer_.data());
    buffered_ = 0;
  }
  // Whole blocks straight from the input, the tail into the buffer.
  const std::size_t blocks = (data.size() - offset) / buffer_.size();
  detail::sha256_blocks(state_, bytes + offset, blocks);  // NOLINT(*-pointer-arithmetic)
  offset += blocks * buffer_.size();
  buffered_ = data.size() - offset;
  std::copy_n(bytes + offset, buffered_, buffer_.begin());  // NOLINT(*-pointer-arithmetic)
}

std::array<std::uint8_t, 32> Sha256::finish() noexcept {
  const std::uint64_t bit_length = total_bytes_ * 8;
  buffer_[buffered_++] = 0x80;
  if (buffered_ > 56) {
    std::fill(buffer_.begin() + static_cast<std::ptrdiff_t>(buffered_), buffer_.end(), std::uint8_t{0});
    compress(buffer_.data());
    buffered_ = 0;
  }
  std::fill(buffer_.begin() + static_cast<std::ptrdiff_t>(buffered_), buffer_.begin() + 56, std::uint8_t{0});
  for (std::size_t i = 0; i < 8; ++i) {
    buffer_[56 + i] = static_cast<std::uint8_t>(bit_length >> (56 - 8 * i));
  }
  compress(buffer_.data());
  std::array<std::uint8_t, 32> out{};
  for (std::size_t i = 0; i < 8; ++i) {
    for (std::size_t b = 0; b < 4; ++b) {
      out[4 * i + b] = static_cast<std::uint8_t>(state_[i] >> (24 - 8 * b));
    }
  }
  return out;
}

std::string Sha256::finish_hex() {
  static constexpr std::string_view kHex = "0123456789abcdef";
  std::string hex;
  hex.reserve(64);
  for (const std::uint8_t byte : finish()) {
    hex.push_back(kHex[byte >> 4]);
    hex.push_back(kHex[byte & 0x0f]);
  }
  return hex;
}

diag::Outcome<std::string> sha256_file_hex(const platform::Path& path) {
  std::ifstream in{path, std::ios::binary};
  if (!in) {
    return diag::make(diag::codes::kPlatformRead, "cannot read " + path.string());
  }
  Sha256 hash;
  std::vector<char> chunk(std::size_t{1} << 20);
  while (in) {
    in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    const auto got = in.gcount();
    if (got > 0) {
      hash.update(std::string_view{chunk.data(), static_cast<std::size_t>(got)});
    }
  }
  if (in.bad()) {
    return diag::make(diag::codes::kPlatformRead, "error while reading " + path.string());
  }
  return hash.finish_hex();
}

}  // namespace hefesto::pdk

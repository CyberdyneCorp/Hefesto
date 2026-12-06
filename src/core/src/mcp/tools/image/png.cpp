// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PNG and PPM helpers of the image tools (see png.hpp).
//
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#include "hefesto/mcp/tools/image/png.hpp"

#include <zlib.h>

#include <array>
#include <cctype>
#include <cstdint>
#include <limits>

#include "hefesto/mcp/codes.hpp"

namespace hefesto::mcp::image {

namespace {

constexpr std::array<unsigned char, 8> kSignature = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
constexpr std::size_t kMaxIdat = std::size_t{1} << 20U;  // bytes per IDAT chunk, as the view export

/// Skips whitespace and `#` comments of a netpbm header.
void skip_space(std::string_view data, std::size_t& at) {
  while (at < data.size()) {
    if (data[at] == '#') {
      while (at < data.size() && data[at] != '\n') {
        ++at;
      }
    } else if (std::isspace(static_cast<unsigned char>(data[at])) != 0) {
      ++at;
    } else {
      return;
    }
  }
}

/// A decimal header number of at most 9 digits.
std::optional<int> header_number(std::string_view data, std::size_t& at) {
  skip_space(data, at);
  int value = 0;
  std::size_t digits = 0;
  while (at < data.size() && std::isdigit(static_cast<unsigned char>(data[at])) != 0 && digits < 9) {
    value = value * 10 + (data[at] - '0');
    ++at;
    ++digits;
  }
  if (digits == 0 || (at < data.size() && std::isdigit(static_cast<unsigned char>(data[at])) != 0)) {
    return std::nullopt;
  }
  return value;
}

void put_u32(std::string& out, std::uint32_t v) {
  for (int shift = 24; shift >= 0; shift -= 8) {
    out += static_cast<char>((v >> static_cast<unsigned>(shift)) & 0xFFU);
  }
}

void put_chunk(std::string& out, std::string_view type, std::string_view data) {
  put_u32(out, static_cast<std::uint32_t>(data.size()));
  std::string body{type};
  body.append(data);
  out += body;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto* bytes = reinterpret_cast<const Bytef*>(body.data());
  put_u32(out, static_cast<std::uint32_t>(crc32(0L, bytes, static_cast<uInt>(body.size()))));
}

std::uint32_t get_u32(std::string_view data, std::size_t at) {
  std::uint32_t v = 0;
  for (std::size_t i = 0; i < 4; ++i) {
    v = (v << 8U) | static_cast<unsigned char>(data[at + i]);
  }
  return v;
}

}  // namespace

std::optional<Rgb> parse_ppm(std::string_view data, int max_side) {
  if (!data.starts_with("P6")) {
    return std::nullopt;
  }
  std::size_t at = 2;
  const std::optional<int> w = header_number(data, at);
  const std::optional<int> h = header_number(data, at);
  const std::optional<int> maxval = header_number(data, at);
  if (!w || !h || !maxval || *maxval != 255 || *w < 1 || *h < 1 || *w > max_side || *h > max_side ||
      at >= data.size() || std::isspace(static_cast<unsigned char>(data[at])) == 0) {
    return std::nullopt;
  }
  ++at;  // the single whitespace byte before the raster
  const std::size_t bytes = static_cast<std::size_t>(*w) * static_cast<std::size_t>(*h) * 3;
  if (data.size() - at < bytes) {
    return std::nullopt;
  }
  return Rgb{*w, *h, std::string{data.substr(at, bytes)}};
}

diag::Outcome<std::string> encode_png(const Rgb& image) {
  const std::size_t row = static_cast<std::size_t>(image.width) * 3;
  std::string raw;
  raw.reserve((row + 1) * static_cast<std::size_t>(image.height));
  for (int y = 0; y < image.height; ++y) {
    raw += '\0';  // filter type 0
    raw.append(image.pixels, static_cast<std::size_t>(y) * row, row);
  }
  uLongf packed_size = compressBound(static_cast<uLong>(raw.size()));
  std::string packed(packed_size, '\0');
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  if (compress2(reinterpret_cast<Bytef*>(packed.data()), &packed_size, reinterpret_cast<const Bytef*>(raw.data()),
                static_cast<uLong>(raw.size()), 6) != Z_OK) {
    return diag::make(codes::kCommandFailed, "zlib failed while compressing the PNG image.");
  }
  packed.resize(packed_size);
  std::string out(kSignature.begin(), kSignature.end());
  std::string ihdr;
  put_u32(ihdr, static_cast<std::uint32_t>(image.width));
  put_u32(ihdr, static_cast<std::uint32_t>(image.height));
  ihdr += std::string{"\x08\x02\x00\x00\x00", 5};  // 8-bit RGB, deflate, filter 0, no interlace
  put_chunk(out, "IHDR", ihdr);
  for (std::size_t at = 0; at < packed.size(); at += kMaxIdat) {
    put_chunk(out, "IDAT", std::string_view{packed}.substr(at, kMaxIdat));
  }
  put_chunk(out, "IEND", {});
  return out;
}

std::optional<PngSize> png_size(std::string_view png) {
  constexpr std::size_t kIhdrEnd = 8 + 8 + 13;
  if (png.size() < kIhdrEnd || png.substr(0, 8) != std::string_view{reinterpret_cast<const char*>(kSignature.data()),
                                                                     kSignature.size()} ||  // NOLINT
      png.substr(12, 4) != "IHDR") {
    return std::nullopt;
  }
  const std::uint32_t w = get_u32(png, 16);
  const std::uint32_t h = get_u32(png, 20);
  constexpr auto kMax = static_cast<std::uint32_t>(std::numeric_limits<int>::max());
  if (w == 0 || h == 0 || w > kMax || h > kMax) {
    return std::nullopt;
  }
  return PngSize{static_cast<int>(w), static_cast<int>(h)};
}

}  // namespace hefesto::mcp::image

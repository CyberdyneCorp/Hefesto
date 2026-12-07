// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PNG and PPM helpers of the image tools (task 13.5). The
// encoder writes what the view export writes (8-bit RGB, filter 0 on every
// row, one zlib stream at level 6), so a PPM converts losslessly.
//
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::mcp::image {

/// A binary PPM (P6, maxval 255) image.
struct Rgb {
  int width = 0;
  int height = 0;
  std::string pixels;  // width * height * 3 bytes, top row first
};

/// Reads a binary PPM with comments and whitespace as netpbm allows; nullopt
/// for anything else, a maxval other than 255, short pixel data, or more
/// than `max_side` pixels per side.
[[nodiscard]] std::optional<Rgb> parse_ppm(std::string_view data, int max_side);

/// The PNG of `image` (DISPLAY-EXPORT-003-like MCP-TOOL-003 when zlib fails).
[[nodiscard]] diag::Outcome<std::string> encode_png(const Rgb& image);

/// Width and height from a PNG's IHDR chunk; nullopt when `png` is not one.
struct PngSize {
  int width = 0;
  int height = 0;
};
[[nodiscard]] std::optional<PngSize> png_size(std::string_view png);

}  // namespace hefesto::mcp::image

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PNG export (design D10): the scene drawn by the scan-converter, then
// the chunks IHDR, IDAT and IEND. IDAT is one zlib stream (deflate level 6,
// window 15, memory level 8, Z_DEFAULT_STRATEGY) of the rows with filter
// type 0 on every row, so the bytes depend on no filter heuristic; it is
// split into IDAT chunks of at most 1 MiB.
//
// Owner: EXPORT.

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "display/export/raster.hpp"
#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/display/export/export.hpp"

namespace hefesto::display {

namespace {

using export_detail::Raster;

constexpr std::size_t kIdatChunk = std::size_t{1} << 20;

void put_u32(std::string& out, std::uint32_t v) {
  out.push_back(static_cast<char>((v >> 24) & 0xFF));
  out.push_back(static_cast<char>((v >> 16) & 0xFF));
  out.push_back(static_cast<char>((v >> 8) & 0xFF));
  out.push_back(static_cast<char>(v & 0xFF));
}

void put_chunk(std::string& out, const char* type, const unsigned char* data, std::size_t size) {
  put_u32(out, static_cast<std::uint32_t>(size));
  const std::size_t start = out.size();
  out.append(type, 4);
  out.append(reinterpret_cast<const char*>(data), size);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto* crc_data = reinterpret_cast<const Bytef*>(out.data() + start);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  put_u32(out, static_cast<std::uint32_t>(crc32(0L, crc_data, static_cast<uInt>(size + 4))));
}

/// Row `y` (from the top) prefixed with filter type 0, RGB or RGBA.
void scanline(const Raster& raster, std::int64_t y, bool alpha, std::vector<unsigned char>& line) {
  const auto w = static_cast<std::size_t>(raster.width());
  const std::size_t channels = alpha ? 4 : 3;
  line.clear();
  line.push_back(0);
  const std::uint8_t* row = raster.row(y);
  for (std::size_t x = 0; x < w; ++x) line.insert(line.end(), row + x * 4, row + x * 4 + channels);
}

/// Feeds `input` to `z` (flush mode `flush`), appending the output to `out`.
int pump(z_stream& z, unsigned char* input, std::size_t size, int flush, std::vector<unsigned char>& out) {
  std::array<unsigned char, 65536> buffer{};
  z.next_in = input;
  z.avail_in = static_cast<uInt>(size);
  int status = Z_OK;
  do {
    z.next_out = buffer.data();
    z.avail_out = static_cast<uInt>(buffer.size());
    status = deflate(&z, flush);
    out.insert(out.end(), buffer.data(), buffer.data() + (buffer.size() - z.avail_out));
  } while (status == Z_OK && (z.avail_in > 0 || z.avail_out == 0));
  return status;
}

/// The zlib stream of the rows, fed one row at a time.
diag::Outcome<std::vector<unsigned char>> deflate_rows(const Raster& raster, bool alpha) {
  z_stream z{};
  if (deflateInit2(&z, 6, Z_DEFLATED, 15, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
    return diag::make(codes::kExportCompress, "PNG export: zlib initialisation failed; nothing written");
  }
  std::vector<unsigned char> out;
  std::vector<unsigned char> line;
  int status = Z_OK;
  for (std::int64_t y = 0; y < raster.height() && status == Z_OK; ++y) {
    scanline(raster, y, alpha, line);
    status = pump(z, line.data(), line.size(), Z_NO_FLUSH, out);
  }
  if (status == Z_OK) status = pump(z, nullptr, 0, Z_FINISH, out);
  deflateEnd(&z);
  if (status != Z_STREAM_END) {
    return diag::make(codes::kExportCompress, "PNG export: zlib compression failed; nothing written");
  }
  return out;
}

std::string png_bytes(const Raster& raster, bool alpha, const std::vector<unsigned char>& idat) {
  std::string out("\x89PNG\r\n\x1a\n", 8);
  std::string header;
  put_u32(header, static_cast<std::uint32_t>(raster.width()));
  put_u32(header, static_cast<std::uint32_t>(raster.height()));
  const std::array<char, 5> tail{8, static_cast<char>(alpha ? 6 : 2), 0, 0, 0};  // depth, colour type, methods
  header.append(tail.data(), tail.size());
  put_chunk(out, "IHDR", reinterpret_cast<const unsigned char*>(header.data()), header.size());  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  for (std::size_t at = 0; at < idat.size(); at += kIdatChunk) {
    put_chunk(out, "IDAT", idat.data() + at, std::min(kIdatChunk, idat.size() - at));
  }
  put_chunk(out, "IEND", nullptr, 0);
  return out;
}

/// The overlay's canvas over the raster.
class RasterCanvas final : public ExportCanvas {
 public:
  explicit RasterCanvas(Raster& raster) : raster_(raster) {}
  [[nodiscard]] int width() const override { return static_cast<int>(raster_.width()); }
  [[nodiscard]] int height() const override { return static_cast<int>(raster_.height()); }
  void fill(int x0, int y0, int x1, int y1, std::uint32_t rgb, double alpha) override {
    export_detail::Rgba8 color = export_detail::rgb_color(rgb);
    color.a = static_cast<std::uint8_t>(std::lround(std::clamp(alpha, 0.0, 1.0) * 255.0));
    raster_.fill_rect(export_detail::PixelRect{x0, y0, x1, y1}, color, nullptr);
  }

 private:
  Raster& raster_;
};

}  // namespace

diag::Status export_png(const LayoutScene& scene, const ExportOptions& options, std::ostream& out) {
  return export_png(scene, options, ExportOverlay{}, out);
}

diag::Status export_png(const LayoutScene& scene, const ExportOptions& options, const ExportOverlay& overlay,
                        std::ostream& out) {
  if (options.width < 1 || options.height < 1 || options.width > kMaxPngSide || options.height > kMaxPngSide) {
    return diag::make(codes::kExportSize, "PNG export size " + std::to_string(options.width) + " x " +
                                              std::to_string(options.height) + " is outside 1.." +
                                              std::to_string(kMaxPngSide) + " pixels per side; nothing written");
  }
  const export_detail::PixelMap map(scene, options);
  export_detail::Rgba8 background = export_detail::background_color(scene, options);
  if (options.transparent_background) background.a = 0;
  Raster raster(map.width(), map.height(), background);
  export_detail::draw_scene(raster, map, scene);
  if (overlay) {
    RasterCanvas canvas(raster);
    overlay(canvas);
  }
  auto idat = deflate_rows(raster, options.transparent_background);
  if (!idat.ok()) return idat.error();
  const std::string bytes = png_bytes(raster, options.transparent_background, idat.value());
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  return diag::Done{};
}

}  // namespace hefesto::display

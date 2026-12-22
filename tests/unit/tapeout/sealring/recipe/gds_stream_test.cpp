// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// write_gds_stream's record-length guard (review of round 3): a record's
// length field is 16 bits, so a polygon past 8,190 points or a name past
// 65,530 bytes was cast to uint16 and silently corrupted the stream. The
// writer now fails with TAPEOUT-SEALRING-050 and writes nothing more.
//
// Owner: RECIPE.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/recipe/gds_stream.hpp"

namespace sr = hefesto::tapeout::sealring;
using hefesto::db::Point;

#define LIMITS "[cap:tapeout-seal-ring][req:Seal ring input limits]"

namespace {

std::vector<Point> polygon(std::size_t points) {
  std::vector<Point> out;
  out.reserve(points);
  for (std::size_t i = 0; i < points; ++i) {
    out.push_back(Point{static_cast<std::int32_t>(i), static_cast<std::int32_t>(i % 2)});
  }
  return out;
}

struct Written {
  hefesto::diag::Outcome<sr::StreamSpan> result;
  std::string bytes;
};

Written write(std::string_view name, const std::vector<Point>& points) {
  std::string bytes;
  const sr::ByteSink sink = [&bytes](std::string_view chunk) -> hefesto::diag::Status {
    bytes.append(chunk);
    return hefesto::diag::Done{};
  };
  const sr::ShapeSource shapes = [&points](const sr::ShapeSink& out) {
    out(sr::GdsLayer{68, 20}, std::span<const Point>{points});
  };
  auto result = sr::write_gds_stream(name, shapes, {}, sink, sr::CancelToken{});
  return {std::move(result), std::move(bytes)};
}

}  // namespace

TEST_CASE("A GDS record longer than 65534 bytes is refused", LIMITS) {
  // 8,190 points plus the closing one: 8,191 * 8 + 4 = 65,532 bytes, the most.
  const Written fits = write("ring", polygon(8190));
  REQUIRE(fits.result.ok());
  CHECK_FALSE(fits.bytes.empty());
  const Written polygon_too_long = write("ring", polygon(8191));
  REQUIRE_FALSE(polygon_too_long.result.ok());
  CHECK(polygon_too_long.result.error().code == sr::codes::kWriteFailed);
  const Written name_too_long = write(std::string(65532, 'n'), polygon(4));
  REQUIRE_FALSE(name_too_long.result.ok());
  CHECK(name_too_long.result.error().code == sr::codes::kWriteFailed);
  CHECK(name_too_long.bytes.size() < 64);  // nothing past the header and BGNLIB
}

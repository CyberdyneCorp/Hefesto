// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IHP's `sealring` PCell, ported from IHP-Open-PDK 5e6d592e
// ihp-sg13g2/libs.tech/klayout/python/sg13g2_pycell_lib/ihp/sealring_code.py
// (genLayout) with geometry.py's generateCorner, combineLayerAndDelete and
// ihpCopyFig, Copyright 2024 IHP PDK Authors, Apache-2.0 (see
// THIRD_PARTY_NOTICES.md). Its tech values come from sg13g2_tech.json
// (Seal_k unused by the code, Cnt_a 0.16, Vn_a 0.19, TV1_a 0.42, TV2_a 0.9,
// edgeBox 25 µm) and its layer numbers from sg13g2.lyp.
//
// Task 6.4 (Q-TAPEOUT-13 Verified, TAPEOUT-SEAL-07 capture run
// 50025353256): the PCell differs from generate_seal.py's Magic assembly on
// every drawn layer, so it is the default IHP ring. Every shape is a
// rectangle; KLayout's merges (combineLayerAndDelete) do not change the
// union the comparators see, so the rectangles are written unmerged. Each
// coordinate is the script's double in µm rounded to the 1 nm database unit;
// the corner copies are rotations about the origin then a move, as
// dbCopyShape does.
// Owner: IHP.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <tuple>
#include <vector>

#include "hefesto/platform/clock.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/ihp/ihp.hpp"

namespace hefesto::tapeout::sealring::ihp {

namespace {

enum class Rot : std::uint8_t { r0, r90, r180, r270 };

struct Box {
  db::Coord x0, y0, x1, y1;
};

db::Coord dbu(double um) {
  return static_cast<db::Coord>(std::llround(um * 1000.0));
}

Box box(double x0, double y0, double x1, double y1) {
  const db::Coord a = dbu(x0), b = dbu(y0), c = dbu(x1), d = dbu(y1);
  return Box{std::min(a, c), std::min(b, d), std::max(a, c), std::max(b, d)};
}

db::Point rotate(db::Point p, Rot r) {
  switch (r) {
    case Rot::r90:
      return {-p.y, p.x};
    case Rot::r180:
      return {-p.x, -p.y};
    case Rot::r270:
      return {p.y, -p.x};
    case Rot::r0:
      break;
  }
  return p;
}

// dbCopyShape: rotate about the origin, then move by (dx, dy) µm.
Box copy(const Box& b, double dx, double dy, Rot r) {
  const db::Point p = rotate({b.x0, b.y0}, r);
  const db::Point q = rotate({b.x1, b.y1}, r);
  const db::Coord mx = dbu(dx), my = dbu(dy);
  return Box{std::min(p.x, q.x) + mx, std::min(p.y, q.y) + my, std::max(p.x, q.x) + mx, std::max(p.y, q.y) + my};
}

struct Shape {
  GdsLayer layer;
  Box box;
};

// sg13g2.lyp: the drawing purposes the PCell uses.
constexpr GdsLayer kActiv{1, 0}, kPsd{14, 0}, kEdgeSeal{39, 0}, kMetal1{8, 0}, kMetal2{10, 0}, kMetal3{30, 0};
constexpr GdsLayer kMetal4{50, 0}, kMetal5{67, 0}, kTopMetal1{126, 0}, kTopMetal2{134, 0}, kPassiv{9, 0};
constexpr GdsLayer kCont{6, 0}, kVia1{19, 0}, kVia2{29, 0}, kVia3{49, 0}, kVia4{66, 0}, kTopVia1{125, 0};
constexpr GdsLayer kTopVia2{133, 0}, kEdgeSealBoundary{39, 4}, kText{63, 0};

constexpr std::array<GdsLayer, 10> kMetals = {kActiv,  kPsd,    kEdgeSeal, kMetal1,    kMetal2,
                                              kMetal3, kMetal4, kMetal5,   kTopMetal1, kTopMetal2};
struct Via {
  GdsLayer layer;
  double width;
};
constexpr std::array<Via, 7> kVias = {{{kCont, 0.16},
                                       {kVia1, 0.19},
                                       {kVia2, 0.19},
                                       {kVia3, 0.19},
                                       {kVia4, 0.19},
                                       {kTopVia1, 0.42},
                                       {kTopVia2, 0.9}}};

// genLayout's constants, µm, in the script's order of computation.
constexpr double kEdgeBox = kPcellEdgeBoxUm;
constexpr double kMaxMetalWidth = 4.2;
constexpr double kMaxMetalLength = kMaxMetalWidth * 2;
constexpr double kCornerWidth = 4.2;
constexpr double kMetalOffset = 3 + kCornerWidth + kEdgeBox;
constexpr double kViaOffset = 5.1 + kCornerWidth + kEdgeBox;
constexpr double kCornerLength = kCornerWidth * 2;
constexpr int kCornerSteps = 4;
constexpr double kCornerEnd = 28.2 + kEdgeBox;
constexpr double kViaLength = 4.2;

// generateCorner: the staircase of `steps` rectangles and the last one up to `end`.
void generate_corner(GdsLayer layer, double sx, double sy, double cw, double cl, double end, double offset,
                     std::vector<Shape>& out) {
  for (int cnt = 0; cnt < kCornerSteps; ++cnt) {
    out.push_back({layer, box(sx - (cw * (cnt + 1)), sy + offset + ((cl - cw) * cnt), sx - (cw * cnt),
                              sy + cl + offset + ((cl - cw) * cnt))});
  }
  out.push_back({layer, box(sx - (cw * (kCornerSteps + 1)), sy + offset + ((cl - cw) * kCornerSteps),
                            sx - (cw * kCornerSteps), end)});
}

// The via shapes of one layer in the lower-left corner.
void corner_vias(const Via& via, std::vector<Shape>& out) {
  const double start = kCornerEnd - (kCornerEnd - (kMaxMetalWidth * (kCornerSteps + 1))) + kMetalOffset -
                       (kMaxMetalWidth / 2) - 0.1;
  const Box base = box(start, kViaOffset, start + via.width, kViaOffset + kViaLength);
  out.push_back({via.layer, base});
  for (int cnt = 1; cnt <= kCornerSteps; ++cnt) {
    out.push_back({via.layer, copy(base, (2 * kViaOffset) + (kViaLength * cnt) + via.width - 0.1,
                                   -kViaLength * (cnt - 1), Rot::r90)});
    out.push_back({via.layer, copy(base, -kMaxMetalWidth * (cnt - 1), (kMaxMetalWidth * (cnt - 1)) - 0.1, Rot::r0)});
  }
  out.push_back({via.layer, box(start, kViaOffset - 0.1, kCornerEnd, kViaOffset - 0.1 + via.width)});
  out.push_back({via.layer, box(kViaOffset - 0.1, kCornerEnd - (kMaxMetalWidth / 2) - 0.1,
                                kViaOffset - 0.1 + via.width, kCornerEnd)});
}

// The lower-left corner group (Passiv, the metals, the vias).
std::vector<Shape> corner_group() {
  std::vector<Shape> group;
  const double cx = 0 + kCornerEnd - (kCornerEnd - (kCornerWidth * (kCornerSteps + 1)));
  group.push_back({kPassiv, box(cx + kEdgeBox, kEdgeBox, kCornerEnd + kEdgeBox, kCornerWidth + kEdgeBox)});
  generate_corner(kPassiv, cx + kEdgeBox, kEdgeBox, kCornerWidth, kCornerLength, kCornerEnd, 0, group);
  const double mx = kCornerEnd - (kCornerEnd - (kMaxMetalWidth * (kCornerSteps + 1))) + kMetalOffset;
  for (const GdsLayer layer : kMetals) {
    generate_corner(layer, mx, 0, kMaxMetalWidth, kMaxMetalLength, kCornerEnd, kMetalOffset, group);
  }
  for (const Via& via : kVias) {
    corner_vias(via, group);
  }
  return group;
}

// The four straight sides of one layer between `a` and `b` from the edge.
void sides(GdsLayer layer, double a, double b, double l, double w, std::vector<Shape>& out) {
  out.push_back({layer, box(a, kCornerEnd, b, w - kCornerEnd)});
  out.push_back({layer, box(kCornerEnd, a, l - kCornerEnd, b)});
  out.push_back({layer, box(l - a, kCornerEnd, l - b, w - kCornerEnd)});
  out.push_back({layer, box(kCornerEnd, w - a, l - kCornerEnd, w - b)});
}

void emit(const Shape& s, const ShapeSink& sink) {
  const std::array<db::Point, 4> points = {db::Point{s.box.x0, s.box.y0}, db::Point{s.box.x1, s.box.y0},
                                           db::Point{s.box.x1, s.box.y1}, db::Point{s.box.x0, s.box.y1}};
  sink(s.layer, points);
}

}  // namespace

void pcell_shapes(double die_x_um, double die_y_um, const ShapeSink& sink) {
  // genLayout: l and w are the PCell's parameters plus 2·edgeBox, the die.
  const double w = (die_y_um - (2 * kEdgeBox)) + (kEdgeBox * 2);
  const double l = (die_x_um - (2 * kEdgeBox)) + (kEdgeBox * 2);
  const std::vector<Shape> group = corner_group();
  for (const Shape& s : group) {
    emit(s, sink);
  }
  // Copy Corners: R180 at (l, w), R90 at (l, 0), R270 at (0, w).
  for (const auto& [dx, dy, r] : {std::tuple{l, w, Rot::r180}, std::tuple{l, 0.0, Rot::r90},
                                  std::tuple{0.0, w, Rot::r270}}) {
    for (const Shape& s : group) {
      emit(Shape{s.layer, copy(s.box, dx, dy, r)}, sink);
    }
  }
  std::vector<Shape> straight;
  sides(kPassiv, kEdgeBox, kCornerWidth + kEdgeBox, l, w, straight);
  for (const GdsLayer layer : kMetals) {
    sides(layer, kMetalOffset, kMetalOffset + kCornerWidth, l, w, straight);
  }
  for (const Via& via : kVias) {
    sides(via.layer, kViaOffset - 0.1, kViaOffset + via.width - 0.1, l, w, straight);
  }
  straight.push_back({kEdgeSealBoundary, box(0, 0, l, w)});
  for (const Shape& s : straight) {
    emit(s, sink);
  }
}

std::vector<StreamText> pcell_texts(double die_x_um, double die_y_um) {
  const double w = (die_y_um - (2 * kEdgeBox)) + (kEdgeBox * 2);
  const double l = (die_x_um - (2 * kEdgeBox)) + (kEdgeBox * 2);
  // 'Device registration size: x={0:.1f} um ; y={1:.1f} um\nCalculated area: {2:.1e} sq mm'.format(l, w, l*w/1e12)
  std::array<char, 160> text{};
  (void)std::snprintf(text.data(), text.size(), "Device registration size: x=%.1f um ; y=%.1f um\nCalculated area: %.1e sq mm",
                      l, w, (l * w) / 1e12);
  return {StreamText{kText, {5000, 5000}, text.data()},
          StreamText{kText, {5000, dbu(w - 10.0)}, "PDK version: Unknown (Not a Git repo or Git not installed)"}};
}

std::array<db::Coord, 2> pcell_die_nm(const RingRequest& request) {
  const auto nm = [](const Decimal& d) { return static_cast<db::Coord>(d.micro / 1000); };
  const db::Coord extra = kPcellDieExtraNm + (2 * nm(request.separation));
  return {nm(request.width) + extra, nm(request.height) + extra};
}

std::array<platform::Path, 2> pcell_output_files(const RingRequest& request) {
  return {request.dir / (std::string{kPcellTop} + ".gds"), request.dir / (std::string{kPcellTop} + ".mag")};
}

namespace {

diag::Status check_pcell_outputs(platform::FileSystem& fs, const RingRequest& request) {
  if (request.force) {
    return diag::Done{};
  }
  for (const platform::Path& path : pcell_output_files(request)) {
    if (fs.exists(path)) {
      return diag::make(codes::kOutputExists, path.string() + " already exists; use -force to replace it");
    }
  }
  return diag::Done{};
}

diag::Diagnostic write_failed(const platform::Path& path, const diag::Diagnostic& why) {
  return diag::make(codes::kWriteFailed, "cannot write " + path.string() + ": " + why.text);
}

diag::Status ensure_dir(platform::FileSystem& fs, const platform::Path& dir) {
  if (dir.empty() || fs.exists(dir)) {
    return diag::Done{};
  }
  if (auto made = fs.create_directories(dir); !made) {
    return write_failed(dir, made.error());
  }
  return diag::Done{};
}

}  // namespace

diag::Outcome<GeneratedRing> generate_ihp_pcell(const RingRequest& request, std::string_view technology,
                                                GenerationHost& host, const CancelToken& cancel) {
  platform::FileSystem& fs = host.services.files;
  if (auto clear = check_pcell_outputs(fs, request); !clear) {
    return clear.error();
  }
  if (auto made = ensure_dir(fs, request.dir); !made) {
    return made.error();
  }
  const auto [x_nm, y_nm] = pcell_die_nm(request);
  const double x = x_nm / 1000.0;
  const double y = y_nm / 1000.0;
  const auto paths = pcell_output_files(request);
  const std::vector<StreamText> texts = pcell_texts(x, y);
  auto span = write_gds_file(
      fs, paths[0], kPcellTop, [x, y](const ShapeSink& shapes) { pcell_shapes(x, y, shapes); }, texts, cancel);
  if (!span) {
    return span.error();
  }
  // ihp-sg13g2 internal units are 5 nm (magscale 1 2 of a 10 nm lambda).
  const auto seconds =
      std::chrono::duration_cast<std::chrono::seconds>(host.services.clock.wall_now().time_since_epoch()).count();
  const std::string mag = vendor_mag(technology, "1 2", seconds, db::Rect{0, 0, x_nm / 5, y_nm / 5},
                                     paths[0].filename().string(), span.value());
  if (auto written = fs.write_atomic(paths[1], mag); !written) {
    return write_failed(paths[1], written.error());
  }
  if (host.progress) {
    host.progress(1.0);
  }
  GeneratedRing ring{std::string{kPcellTop}, {paths.begin(), paths.end()}, {}};
  ring.geometry.outer = db::Rect{0, 0, x_nm, y_nm};
  ring.geometry.inner = db::Rect{kPcellBandNm, kPcellBandNm, x_nm - kPcellBandNm, y_nm - kPcellBandNm};
  return ring;
}

}  // namespace hefesto::tapeout::sealring::ihp

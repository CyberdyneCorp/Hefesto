// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The PNM writer (capability plot-output "PNM rasterisation and file
// format", "Plot output safety and limits"; m10-plot-route design D9, D18):
// the paint bounding box, the plan, then strips from the top, each cleared
// to the background, painted with every plotted tile (contacts once, on
// their home plane, as DBTreeSrUniqueTiles) and rendered to `P6` rows.
//
// Both searches cover every plane from Magic's PL_PAINTBASE on, as
// DBTreeSrTiles and DBTreeSrUniqueTiles do: the DRC error and router-hint
// planes, and with magic-compat ON the DRC check plane, whose `checkpaint`
// areas (the edits still to check, grown by the DRC halo) enter the image's
// bounding box though they are never drawn (Q-MISC-136, Q-MISC-137).
//
// With no `plot` section Magic prints its warning and derives the colours
// from the display styles (Magic 8.3.694 crashed on the MISC-PLOT-11 run
// that reached this path); Hefesto prints the warning and plots with those
// defaults in both magic-compat settings.
//
// Ported from Magic VLSI 8.3.694 plot/plotPNM.c (PlotPNM, pnmBBOX,
// pnmTile), Copyright (C) 2000 Cornell University and (C) 2004 MultiGiG,
// Inc. (see THIRD_PARTY_NOTICES.md).
//
// Owner: PNM.

#include "hefesto/plot/pnm/pnm.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/connect/tree.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/tech/technology.hpp"
#include "plot/pnm/raster.hpp"
#include "plot/tech/reader.hpp"

namespace hefesto::plot {

namespace {

using pnm_detail::Plan;
using pnm_detail::PlanError;
using pnm_detail::Raster;

constexpr std::string_view kNoSection = "PLOT-PNM-001";
constexpr std::string_view kDownsampleCap = "PLOT-PNM-002";
constexpr std::string_view kTooLarge = "PLOT-PNM-003";
constexpr std::string_view kBadWidth = "PLOT-PNM-004";
constexpr std::string_view kInitFailed = "PLOT-PNM-005";
constexpr std::string_view kEmpty = "PLOT-PNM-006";
constexpr std::string_view kForced = "PLOT-PNM-007";
constexpr std::string_view kDimensions = "PLOT-PNM-008";
constexpr std::string_view kInterrupted = "PLOT-PNM-009";
constexpr std::string_view kNoTechnology = "PLOT-PNM-010";

/// GEOCLIP.
db::Rect clip_to(const db::Rect& r, const db::Rect& area) noexcept {
  return db::Rect{std::max(r.x0, area.x0), std::max(r.y0, area.y0), std::min(r.x1, area.x1),
                  std::min(r.y1, area.y1)};
}

/// A root-coordinate rectangle from 64-bit bounds, clamped to the usable
/// plane (the strips of a plot near the plane edge reach beyond it; there is
/// no paint there).
db::Rect plane_rect(std::int64_t x0, std::int64_t y0, std::int64_t x1, std::int64_t y1) noexcept {
  const auto clamp = [](std::int64_t v) {
    return static_cast<db::Coord>(std::clamp<std::int64_t>(v, db::kPlaneMin, db::kPlaneMax));
  };
  return db::Rect{clamp(x0), clamp(y0), clamp(x1), clamp(y1)};
}

/// The PNM colours of a technology with no `plot` section: PlotPNMTechInit
/// and PlotPNMTechFinal, which apply `default`.
PlotTech default_paint(const tech::Technology& tech, const StyleSource& styles) {
  diag::NullSink quiet;
  tech::Reporter rep(quiet);
  detail::PnmHandler handler(tech, styles, rep);
  PlotTech out;
  handler.finish(out);
  out.has_section = false;
  return out;
}

class Writer {
 public:
  Writer(const Region& region, const PlotTech& paint, const Params& params, const PlotContext& context,
         const PnmScene& scene)
      : region_(region),
        paint_(paint),
        params_(params),
        context_(context),
        null_display_(context.magic_compat && scene.null_display) {
    const tech::Technology& tech = *scene.technology;
    for (std::size_t p = 0; p < tech.plane_count(); ++p) {
      home_.push_back(tech.home_plane_types(static_cast<tech::PlaneId>(p)));
    }
  }

  diag::Outcome<PnmInfo> run(int width, std::ostream& out);

 private:
  void say(std::string_view code, std::string text) const {
    if (context_.sink != nullptr) {
      context_.sink->emit(diag::make(code, std::move(text)));
    }
  }
  [[nodiscard]] bool search(const db::Rect& area, const connect::TileFn& visit) const;
  [[nodiscard]] std::optional<db::Rect> paint_bbox() const;
  [[nodiscard]] diag::Outcome<Plan> plan(const db::Rect& bb, int width) const;
  void report_forced(const Plan& plan) const;
  [[nodiscard]] bool paint_strip(Raster& raster, const db::Rect& strip) const;
  [[nodiscard]] bool paint_tile(Raster& raster, const connect::TreeTile& found, const db::Rect& strip) const;
  [[nodiscard]] PnmInfo strips(const Plan& plan, const db::Rect& bb, std::ostream& out) const;
  [[nodiscard]] bool cancelled() const noexcept {
    return context_.cancel != nullptr && context_.cancel->load(std::memory_order_relaxed);
  }

  const Region& region_;
  const PlotTech& paint_;
  const Params& params_;
  const PlotContext& context_;
  std::vector<tech::TypeMask> home_;  // DBHomePlaneTypes per plane
  bool null_display_;                 // Q-MISC-108: display-derived write masks are 0
};

/// The tiles of `def`'s planes from `first` on overlapping `area` (def
/// coordinates) whose type is in `types`, plane by plane.
bool plane_tiles(const db::CellDef& def, tech::PlaneId first, const db::Rect& area, const tech::TypeMask& types,
                 connect::TreeTile& found, const connect::TileFn& visit) {
  found.def = &def;
  const auto report = [&](const db::TileView& t) {
    found.tile = t;
    return visit(found);
  };
  for (std::size_t p = first; p < def.plane_count(); ++p) {
    found.plane = static_cast<tech::PlaneId>(p);
    if (!def.plane(found.plane).enumerate(area, types, report)) {
      return false;
    }
  }
  return true;
}

bool Writer::search(const db::Rect& area, const connect::TileFn& visit) const {
  // DBTreeSrTiles from PL_PAINTBASE: each descended cell's planes, then its
  // children. Q-MISC-137: magic-compat OFF leaves out the DRC check plane
  // (bookkeeping of the checker, never drawn).
  const tech::PlaneId first = context_.magic_compat ? tech::kPlaneDrcCheck : tech::kPlaneDrcError;
  return connect::search_tree_defs(
      *region_.root, area, region_.expanded, context_.magic_compat,
      [&](const db::CellDef& def, const db::Transform& to_root, const std::string& path) {
        connect::TreeTile found;
        found.to_root = to_root;
        found.path = &path;
        return plane_tiles(def, first, connect::to_local(to_root, area), region_.layers, found, visit);
      });
}

std::optional<db::Rect> Writer::paint_bbox() const {
  // pnmBBOX over DBTreeSrTiles: every plotted tile, clipped to the area.
  std::optional<db::Rect> bb;
  const auto visit = [&](const connect::TreeTile& found) {
    if (!found.tile.split && found.tile.type == tech::kSpace) {
      return true;
    }
    const db::Rect r = clip_to(db::apply(found.to_root, found.tile.area), region_.area);
    bb = bb ? db::Rect{std::min(bb->x0, r.x0), std::min(bb->y0, r.y0), std::max(bb->x1, r.x1),
                       std::max(bb->y1, r.y1)}
            : r;
    return true;
  };
  (void)search(region_.area, visit);
  return bb;
}

diag::Outcome<Plan> Writer::plan(const db::Rect& bb, int width) const {
  const Plan plan = pnm_detail::make_plan(bb, width, params_.pnm_maxmem, params_.pnm_downsample);
  if (plan.error == PlanError::too_large) {
    return diag::make(kTooLarge, "PNM image would be " + std::to_string(plan.im_x) + " x " +
                                     std::to_string(plan.im_y) +
                                     " pixels; at most 65535 pixels on a side can be plotted.");
  }
  if (plan.error == PlanError::downsample_cap) {
    return diag::make(kDownsampleCap,
                      "PNM plot does not fit in pnmmaxmem (" + std::to_string(params_.pnm_maxmem) +
                          " KB) with at most 2^15 downsampling; nothing written.");
  }
  return plan;
}

void Writer::report_forced(const Plan& plan) const {
  if (!plan.forced()) {
    return;
  }
  say(kForced, std::to_string(plan.downsample) + "X downsampling forced by memory size requirements.");
  say(kForced, "Current: " + std::to_string(params_.pnm_maxmem) +
                   " KB; Required for non-downsampled image: " + std::to_string(plan.required_kb) + " KB");
  say(kForced, "Use \"plot parameter pnmmaxmem\" to increase allocation.");
}

bool Writer::paint_tile(Raster& raster, const connect::TreeTile& found, const db::Rect& strip) const {
  // DBTreeSrUniqueTiles: a type only on its home plane (contacts once).
  const tech::TileType type = found.tile.type;
  if (type == tech::kSpace || found.plane >= home_.size() || !home_[found.plane].test(type)) {
    return true;
  }
  // A type outside the user types, or with no write mask, is not drawn
  // (Magic reads PaintStyles out of bounds for the former).
  if (type >= paint_.pnm_paint.size()) {
    return true;
  }
  const PnmPaint& style = paint_.pnm_paint[type];
  if ((null_display_ ? style.null_display_wmask : style.wmask) == 0) {
    return true;
  }
  const Rgb color = paint_.pnm_paint[type].color;
  const db::Rect source = db::apply(found.to_root, found.tile.area);
  if (found.tile.split) {
    raster.paint_triangle(source, db::transform_triangle(found.to_root, found.tile.diagonal, found.tile.right_side),
                          strip, color);
    return true;
  }
  return raster.paint_rect(clip_to(source, strip), color);
}

bool Writer::paint_strip(Raster& raster, const db::Rect& strip) const {
  const auto visit = [&](const connect::TreeTile& found) { return paint_tile(raster, found, strip); };
  return search(strip, visit);
}

PnmInfo Writer::strips(const Plan& plan, const db::Rect& bb, std::ostream& out) const {
  PnmInfo info{static_cast<int>(plan.im_x), static_cast<int>(plan.im_y), plan.downsample, false, false};
  const auto background = static_cast<std::uint8_t>(params_.pnm_background & 0xff);
  Raster raster(plan, background);
  const pnm_detail::Kernel kernel = pnm_detail::make_kernel(plan);
  const std::int64_t halo = plan.s.over_2;
  const std::int64_t x0 = bb.x0 - halo;
  const std::int64_t x1 = bb.x1 + halo;
  std::int64_t top = bb.y1 + halo;
  std::int64_t im_yoffset = plan.im_y - 1;
  for (int iter = 1; im_yoffset >= 0; ++iter) {
    if (iter % 10 == 0 && context_.progress) {
      std::array<char, 64> text{};
      const float done = 100.0F * static_cast<float>(plan.im_y - im_yoffset + 1) / static_cast<float>(plan.im_y);
      (void)std::snprintf(text.data(), text.size(), "%g%% done", static_cast<double>(done));
      context_.progress(text.data());
    }
    const std::int64_t bottom = top - plan.tile_ysize;
    raster.reset(x0, bottom);
    if (cancelled()) {
      say(kInterrupted, " *** interrupted ***");
      info.interrupted = true;
      return info;
    }
    (void)paint_strip(raster, plane_rect(x0, bottom, x1, top));
    if (!pnm_detail::render_strip(raster, plan, kernel, im_yoffset, context_.cancel, out)) {
      say(kInterrupted, " *** interrupted ***");
      info.interrupted = true;
      return info;
    }
    im_yoffset -= plan.y_pixels;
    top -= plan.tile_ydelta;
  }
  info.written = true;
  return info;
}

diag::Outcome<PnmInfo> Writer::run(int width, std::ostream& out) {
  if (width <= 0) {
    return diag::make(kBadWidth, "PNM module given negative pixel width; cannot plot");
  }
  if (paint_.init_failed) {
    return diag::make(kInitFailed, "PNM module initialization had failed; cannot plot");
  }
  const std::optional<db::Rect> bb = paint_bbox();
  if (!bb || bb->is_null()) {
    say(kEmpty, "Empty region, no plot");
    return PnmInfo{};
  }
  auto planned = plan(*bb, width);
  if (!planned.ok()) {
    return planned.error();
  }
  const Plan& p = planned.value();
  report_forced(p);
  out << "P6\n" << p.im_x << ' ' << p.im_y << "\n255\n";
  say(kDimensions, "PNM image dimensions: " + std::to_string(p.im_x) + " x " + std::to_string(p.im_y));
  return strips(p, *bb, out);
}

}  // namespace

diag::Outcome<PnmInfo> write_pnm(const Region& region, const PlotTech& plot_tech, const Params& params,
                                 const PlotContext& context, int width, std::ostream& out, const PnmScene& scene) {
  if (scene.technology == nullptr || region.root == nullptr) {
    return diag::make(kNoTechnology, "plot pnm: no technology or no cell to plot");
  }
  if (plot_tech.has_section) {
    return Writer(region, plot_tech, params, context, scene).run(width, out);
  }
  if (context.sink != nullptr) {
    context.sink->emit(diag::make(kNoSection, "Warning:  No plot section in techfile, using defaults."));
  }
  const PlotTech defaults = default_paint(*scene.technology, scene.styles);
  return Writer(region, defaults, params, context, scene).run(width, out);
}

}  // namespace hefesto::plot

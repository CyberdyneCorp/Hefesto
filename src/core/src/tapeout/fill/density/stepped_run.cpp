// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sky130 stepped density check, geometry part (openspec/changes/m13-tapeout-fill
// design D9, D13): the extent, the 70 µm step, and per tile what the script
// asks Magic to do: `flatten -dobbox -nolabels tile`, then `cif list cover`
// of each density layer over the tile cell's bounding box. The top cell is
// flattened once into a private library and each tile copies its box from
// that copy, as Hefesto's `flatten -dobox` does. Tiles run on worker threads,
// each with its own scratch cell and plane pool; results are stored by tile
// index, so the result does not depend on the thread count.
// Ported from open_pdks @ c6df28c1 sky130/custom/scripts/check_density.py
// (lines 180-275, the Tcl script it runs in Magic); open_pdks is Apache-2.0
// (THIRD_PARTY_NOTICES.md).
//
// Owner: COVERAGE.

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "hefesto/cmd/coordinates.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/editor/coordinate_units.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/hints/hints.hpp"
#include "hefesto/mask/gen/generate.hpp"
#include "hefesto/tapeout/fill/density/coverage.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/stepped.hpp"

namespace hefesto::tapeout::fill {

namespace {

// What every worker reads; nothing here changes while the tiles run.
struct TileInputs {
  const tech::Technology* technology = nullptr;
  const db::CellDef* flat = nullptr;
  const mask::OutputStyle* style = nullptr;
  mask::GenerationSource source;
  SteppedShape shape;
  std::int64_t scale_squared = 1;
  bool magic_compat = true;
};

// The script's extent: FIXED_BBOX of the top cell, else its bounding box.
std::pair<db::Rect, bool> extent_of(const db::CellDef& top) {
  const db::PropertyValue* value = top.properties().find("FIXED_BBOX");
  if (value != nullptr) {
    if (const auto* dims = std::get_if<db::DimensionList>(value); dims != nullptr && dims->values.size() >= 4) {
      const auto& v = dims->values;
      return {db::Rect{v[0], v[1], v[2], v[3]}, true};
    }
  }
  return {top.bbox(), false};
}

// `box size 70um 70um`: the step in internal units in the session's units.
diag::Outcome<std::int64_t> session_step(const editor::EditorState& editor, bool magic_compat) {
  const cmd::CoordinateUnits units = editor::coordinate_units(editor, magic_compat);
  cmd::DistanceRequest request;
  request.relative = true;
  diag::Outcome<std::int32_t> d = cmd::parse_distance("70um", units, request);
  if (!d.ok()) {
    return d.error();
  }
  if (d.value() <= 0) {
    return diag::make(codes::kDensityLimit, "The 70um density step is " + std::to_string(d.value()) +
                                                 " internal units; it must be at least 1.");
  }
  return std::int64_t{d.value()};
}

// MASK-GEN-001 unless the style has every measured layer.
diag::Status check_style_layers(const mask::OutputStyle& style) {
  for (const SteppedLayer& layer : stepped_layers()) {
    diag::Outcome<mask::LayerSelection> sel = mask::select_layers(style, layer.cif_layer);
    if (!sel.ok()) {
      return sel.error();
    }
  }
  return diag::Done{};
}

tech::TypeMask all_but_space() {
  tech::TypeMask paint = tech::TypeMask::all();
  paint.set(tech::kSpace, false);
  return paint;
}

// One worker's state: its plane pool and the measurement of one tile.
class TileMeasurer {
 public:
  explicit TileMeasurer(const TileInputs& in) : in_(in) {}

  diag::Outcome<SteppedTile> measure(std::int64_t x, std::int64_t y) {
    const db::Rect box = in_.shape.tile_box(x, y);
    // flatten -dobbox -nolabels tile: the box's paint and hints, then the
    // cell's bounding box (the reference denominator, Q-TAPEOUT-5).
    db::CellDef tile("tile", in_.technology->plane_count());
    tile.flags().available = true;
    (void)db::copy_paint(*in_.flat, box, db::kIdentity, tile, *in_.technology, all_but_space());
    hints::copy_hints(*in_.flat, tile, db::kIdentity, box);
    db::recompute_bbox(tile, in_.magic_compat);
    const db::Rect inside{box.x0, box.y0, std::min(box.x1, in_.shape.extent.x1), std::min(box.y1, in_.shape.extent.y1)};
    // The true numerator counts only the paint inside the extent
    // (Q-TAPEOUT-75 (b)); the reference still measures past it, as the
    // script does.
    const db::Rect bbox = tile.bbox();
    const db::Rect clipped{bbox.x0, bbox.y0, std::min(bbox.x1, inside.x1), std::min(bbox.y1, inside.y1)};
    SteppedTile out;
    const auto& layers = stepped_layers();
    for (std::size_t l = 0; l < kSteppedLayerCount; ++l) {
      diag::Outcome<CoverageArea> c = measure_coverage(in_.source, *in_.style, tile, layers[l].cif_layer, bbox, ctx_);
      if (!c.ok()) {
        return c.error();
      }
      out.reference[l] = static_cast<double>(c.value().value());
      out.covered[l] = c.value().covered;
      if (clipped != bbox) {
        diag::Outcome<std::int64_t> t = covered_inside(tile, layers[l].cif_layer, clipped);
        if (!t.ok()) {
          return t.error();
        }
        out.covered[l] = t.value();
      }
    }
    out.area = inside.width() * inside.height() * in_.scale_squared;
    return out;
  }

 private:
  // The covered area of `layer` over `area`; nothing when `area` is empty.
  diag::Outcome<std::int64_t> covered_inside(const db::CellDef& tile, std::string_view layer, const db::Rect& area) {
    if (area.x1 <= area.x0 || area.y1 <= area.y0) {
      return std::int64_t{0};
    }
    diag::Outcome<CoverageArea> c = measure_coverage(in_.source, *in_.style, tile, layer, area, ctx_);
    if (!c.ok()) {
      return c.error();
    }
    return c.value().covered;
  }

  const TileInputs& in_;
  mask::GenerationContext ctx_;
};

// The tiles of a run, measured by a pool of workers and kept by index.
class TileRun {
 public:
  TileRun(const TileInputs& in, const RunControls& controls)
      : in_(in), controls_(controls), count_(static_cast<std::size_t>(in.shape.tile_count())),
        total_(stepped_progress_total(in.shape)), tiles_(count_) {}

  diag::Outcome<std::vector<SteppedTile>> run() {
    const std::size_t workers = worker_count();
    std::vector<std::thread> pool;
    pool.reserve(workers - 1);
    for (std::size_t i = 1; i < workers; ++i) {
      pool.emplace_back([this] { work(); });
    }
    work();
    for (std::thread& t : pool) {
      t.join();
    }
    if (cancelled_.load()) {
      return diag::make(codes::kDensityCancelled, "The density check was cancelled; nothing was reported.");
    }
    if (error_) {  // the first error by tile index
      return std::move(*error_);
    }
    return std::move(tiles_);
  }

 private:
  [[nodiscard]] std::size_t worker_count() const {
    std::size_t n = controls_.threads != 0 ? controls_.threads : std::thread::hardware_concurrency();
    return std::clamp<std::size_t>(n, 1, std::max<std::size_t>(count_, 1));
  }

  [[nodiscard]] bool stop_requested() {
    if (controls_.cancel != nullptr && controls_.cancel->load(std::memory_order_relaxed)) {
      cancelled_.store(true);
    }
    return cancelled_.load();
  }

  void work() {
    TileMeasurer measurer(in_);
    for (std::size_t i = next_.fetch_add(1); i < count_ && !stop_requested(); i = next_.fetch_add(1)) {
      const auto xtiles = static_cast<std::size_t>(in_.shape.xtiles);
      diag::Outcome<SteppedTile> t = measurer.measure(static_cast<std::int64_t>(i % xtiles),
                                                      static_cast<std::int64_t>(i / xtiles));
      if (t.ok()) {
        tiles_[i] = std::move(t).value();
      } else {
        record_error(i, t.error());
      }
      report();
    }
  }

  void report() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++done_;
    if (controls_.progress) {
      controls_.progress(done_, total_);
    }
  }

  // Keeps only the error of the lowest tile index, so the result does not
  // depend on the thread count.
  void record_error(std::size_t index, diag::Diagnostic error) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!error_ || index < error_index_) {
      error_index_ = index;
      error_ = std::move(error);
    }
  }

  const TileInputs& in_;
  const RunControls& controls_;
  std::size_t count_;
  std::uint64_t total_;
  std::vector<SteppedTile> tiles_;
  std::optional<diag::Diagnostic> error_;
  std::size_t error_index_ = 0;
  std::atomic<std::size_t> next_{0};
  std::atomic<bool> cancelled_{false};
  std::mutex mutex_;
  std::uint64_t done_ = 0;
};

// The grid of `request.top` with the step resolved and checked.
diag::Outcome<SteppedResult> grid_of(const SteppedRequest& request) {
  std::int64_t step = request.step;
  if (step <= 0) {
    diag::Outcome<std::int64_t> s = session_step(*request.session, request.magic_compat);
    if (!s.ok()) {
      return s.error();
    }
    step = s.value();
  }
  const auto [extent, fixed] = extent_of(*request.top);
  SteppedResult grid;
  grid.shape = stepped_shape(extent, step, step);
  grid.fixed_bbox = fixed;
  const std::uint64_t cap = request.controls.limits.max_windows_per_rule;
  const diag::Status ok = check_stepped_shape(grid.shape, cap);
  // Q-TAPEOUT-247: magic-compat ON measures a too-small layout's tiles
  // first, as check_density.py does; a grid without tiles fails at once in
  // both modes (Q-TAPEOUT-124).
  const bool measure_anyway = !ok.ok() && ok.error().code == codes::kLayoutTooSmall && request.magic_compat &&
                              grid.shape.xtiles > 0 && grid.shape.ytiles > 0;
  if (!ok.ok() && !measure_anyway) {
    return ok.error();
  }
  if (measure_anyway) {
    if (diag::Status tiles = check_stepped_tiles(grid.shape, cap); !tiles.ok()) {
      return tiles.error();
    }
    grid.too_small = true;
    grid.pass = false;
  }
  return grid;
}

}  // namespace

diag::Outcome<SteppedResult> stepped_check(const SteppedRequest& request) {
  diag::Outcome<SteppedResult> grid = grid_of(request);
  if (!grid.ok()) {
    return grid.error();
  }
  const editor::EditorState& editor = *request.session;
  diag::Outcome<std::shared_ptr<const mask::OutputStyle>> style =
      density_style(editor, request.style, request.magic_compat);
  if (!style.ok()) {
    return style.error();
  }
  const diag::Status layers = check_style_layers(*style.value());
  if (!layers.ok()) {
    return layers.error();
  }
  db::CellLibrary scratch;
  db::FlattenOptions options;
  options.labels = db::FlattenLabels::none;
  options.magic_compat = request.magic_compat;
  diag::Outcome<db::CellDef*> flat =
      db::flatten_to_new(scratch, *request.top, "__density_flat__", *editor.technology, options);
  if (!flat.ok()) {
    return flat.error();
  }
  const std::int64_t scale = std::max(style.value()->scale.scale_factor, 1);
  const TileInputs inputs{editor.technology.get(), flat.value(), style.value().get(),
                          coverage_source(editor, request.magic_compat), grid.value().shape, scale * scale,
                          request.magic_compat};
  diag::Outcome<std::vector<SteppedTile>> tiles = TileRun(inputs, request.controls).run();
  if (!tiles.ok()) {
    return tiles.error();
  }
  if (grid.value().too_small) {
    grid.value().tiles = std::move(tiles).value();
    return grid;
  }
  const SteppedBounds bounds = request.rules != nullptr ? stepped_bounds(*request.rules) : bundled_stepped_bounds();
  diag::Outcome<SteppedResult> result = aggregate_stepped(grid.value().shape, tiles.value(), request.controls,
                                                         static_cast<std::uint64_t>(grid.value().shape.tile_count()),
                                                         bounds);
  if (result.ok()) {
    result.value().fixed_bbox = grid.value().fixed_bbox;
    result.value().tiles = std::move(tiles).value();
  }
  return result;
}

}  // namespace hefesto::tapeout::fill

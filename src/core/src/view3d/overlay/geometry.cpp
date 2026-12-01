// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Net and point geometry of the overlays (geometry.hpp; openspec/changes/
// m10-3d-view/design.md D16). The net search calls `connect` directly
// (hierarchical, from the window's rendered cell). The tiles found are
// painted into a scratch cell of the net (the search can report a tile
// more than once) and read back as prisms, then into a second scratch cell
// of every drawn net so a later seed on the same net is skipped.
// add_net_within keeps each net it searched in a cell of its own, keyed by
// the seed, and reads back only the tiles inside the requested rectangle.
//
// Owner: OVERLAY (round 7).

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <tuple>
#include <utility>

#include "hefesto/connect/search.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/view3d/client/scene.hpp"
#include "hefesto/view3d/client/session.hpp"
#include "hefesto/view3d/overlay/geometry.hpp"

namespace hefesto::view3d::overlay {

namespace {

struct ZRange {
  float bottom = 0.0F;
  float top = 0.0F;
};

void widen(std::optional<ZRange>& range, const DrawHeight& d) {
  const float top = d.height + d.thickness;
  range = range ? ZRange{std::min(range->bottom, d.height), std::max(range->top, top)} : ZRange{d.height, top};
}

/// The drawn stack's range: the lowest h and highest h + t of its layers;
/// without drawn layers (a session with no display styles), of the tile
/// types with a height or thickness.
ZRange stack_range(const LayerStack& stack, const tech::Technology& tech) {
  std::optional<ZRange> range;
  for (std::size_t i = 0; i < stack.size(); ++i) {
    widen(range, stack.draw_height(static_cast<LayerId>(i)));
  }
  const bool drawn = range.has_value();
  for (std::size_t t = 1; !drawn && t < tech.type_count(); ++t) {
    db::TileView view;
    view.type = static_cast<tech::TileType>(t);
    const DrawHeight d = stack.tile_height(view);
    if (d.height != 0.0F || d.thickness != 0.0F) {
      widen(range, d);
    }
  }
  return range.value_or(ZRange{});
}

/// The factor that brings the layout-layer stack's heights (internal units
/// in both settings) into the units the window draws its own stack in: in
/// mask-layer mode with magic-compat ON the mask heights are the `render`
/// values as stored (µm, Q-MISC-72) and the tab's s_z divides by µm per
/// internal unit (task 17.2), so the layout heights are converted to µm
/// (times the stack's µm per internal unit); 1 otherwise, also when that
/// value is unknown (0, negative or not finite).
double z_factor(const WindowState& window, const LayerStack& stack, bool magic_compat) noexcept {
  const double microns = stack.microns_per_unit();
  if (window.mode != Mode::mask_layer || !magic_compat || !std::isfinite(microns) || microns <= 0.0) {
    return 1.0;
  }
  return microns;
}

/// The 1x1 location rectangle of a seed, kept inside the coordinate range
/// (a node at the largest coordinate takes the unit to its left or below).
db::Rect seed_rect(db::Point p) noexcept {
  constexpr db::Coord kMax = std::numeric_limits<db::Coord>::max();
  const db::Coord x0 = p.x == kMax ? p.x - 1 : p.x;
  const db::Coord y0 = p.y == kMax ? p.y - 1 : p.y;
  return db::Rect{x0, y0, x0 + 1, y0 + 1};
}

db::Rect clip_rect(const db::Rect& r, const db::Rect& clip) noexcept {
  return db::Rect{std::max(r.x0, clip.x0), std::max(r.y0, clip.y0), std::min(r.x1, clip.x1),
                  std::min(r.y1, clip.y1)};
}

}  // namespace

struct NetGeometry::Impl : connect::NetVisitor {
  Impl(const MeshModel& mesh, const editor::EditorState& editor, const WindowState& window,
       const GeometryOptions& opts)
      : options(opts),
        scale(mesh.units_per_root > 0 ? static_cast<double>(mesh.units_per_root) : 1.0),
        clip(window.cut_box.value_or(db::whole_plane())) {
    if (editor.technology == nullptr) {
      return;
    }
    tech = editor.technology.get();
    root = editor.cells.find(window.cell);
    if (options.stack == nullptr) {
      owned_stack = layout_stack(editor, options.magic_compat);
    }
    stack = options.stack != nullptr ? options.stack : &*owned_stack;
    z_scale = static_cast<float>(z_factor(window, *stack, options.magic_compat));
    const ZRange r = stack_range(*stack, *tech);
    range = ZRange{r.bottom * z_scale, r.top * z_scale};
    visited.emplace("(3d overlay)", tech->plane_count());
  }

  /// Paints the tile into the net's scratch cell: the search may report a
  /// tile more than once, so the prisms are read back from the paint.
  bool on_tile(const connect::NetTile& t) override {
    if (++visits > options.limits.max_tile_visits) {
      truncated = true;
      return false;
    }
    paint(target->plane(t.plane), t.plane, t.tile);
    return true;
  }

  /// Searches the net of `type` material under `area` into `into`.
  void search(const db::Rect& area, tech::TileType type, db::CellDef& into) {
    connect::SearchStart start;
    start.area = area;
    start.types = tech::TypeMask::of(type);
    connect::SearchOptions opts;
    opts.magic_compat = options.magic_compat;
    target = &into;
    (void)connect::search_hierarchical(*root, *tech, start, opts, *this);
    target = nullptr;
  }

  /// The net under `seed`, searched on first use.
  const db::CellDef& kept_net(const NetSeed& seed) {
    auto [it, added] = kept.try_emplace(std::tuple{seed.location.x, seed.location.y, seed.type},
                                        "(3d overlay kept net)", tech->plane_count());
    if (added) {
      search(seed_rect(seed.location), seed.type, it->second);
    }
    return it->second;
  }

  /// Adds the tiles of `cell` overlapping `area`, each cut to `area` (on
  /// its type's home plane once).
  void read_within(const db::CellDef& cell, const db::Rect& area) {
    tech::TypeMask types = tech::TypeMask::all();
    types.clear_type(tech::kSpace);
    for (std::size_t p = tech::kFirstUserPlane; p < cell.plane_count() && !truncated; ++p) {
      const auto id = static_cast<tech::PlaneId>(p);
      (void)cell.plane(id).enumerate(area, types, [&](const db::TileView& tile) {
        if (tech->home_plane(tile.type) != id) {
          return true;  // a contact's image on another plane
        }
        return add_box(clip_rect(tile.area, area), tile.type);
      });
    }
  }

  void paint(db::Plane& plane, tech::PlaneId id, const db::TileView& tile) const {
    const db::PaintRow row = db::paint_row(*tech, id, tile.type);
    if (tile.split) {
      (void)plane.paint_triangle(tile.area, tile.diagonal, tile.right_side, row);
    } else {
      (void)plane.paint(tile.area, row);
    }
  }

  /// Adds the prisms of the net painted by the last search (each tile on
  /// its type's home plane once) and marks its paint as drawn.
  void read_net() {
    tech::TypeMask types = tech::TypeMask::all();
    types.clear_type(tech::kSpace);
    // The whole plane, not the cut box: every tile of the net is marked
    // drawn, so a later seed outside the cut box is skipped too (add_box
    // clips). A net cut by the tile-visit cap is drawn as far as found.
    for (std::size_t p = tech::kFirstUserPlane; p < net->plane_count(); ++p) {
      const auto id = static_cast<tech::PlaneId>(p);
      (void)net->plane(id).enumerate(db::whole_plane(), types, [&](const db::TileView& tile) {
        if (tech->home_plane(tile.type) != id) {
          return true;  // a contact's image on another plane
        }
        paint(visited->plane(id), id, tile);
        return add_box(tile.area, tile.type);  // false: the prism cap stops the read
      });
    }
  }

  /// Whether `type` material overlapping `area` was drawn already.
  [[nodiscard]] bool seen(const db::Rect& area, tech::TileType type) const {
    const std::optional<tech::PlaneId> plane = tech->home_plane(type);
    if (!plane) {
      return false;
    }
    return !visited->plane(*plane).enumerate(area, tech::TypeMask::of(type), [&](const db::TileView& tile) {
      return !db::overlap(tile.area, area);
    });
  }

  [[nodiscard]] DrawHeight height_of(tech::TileType type) const {
    db::TileView view;
    view.type = type;
    return stack->tile_height(view);
  }

  [[nodiscard]] ZRange z_of(std::optional<tech::TileType> type) const {
    if (type) {
      const DrawHeight d = height_of(*type);
      if (d.thickness > 0.0F || d.height != 0.0F) {
        return ZRange{d.height * z_scale, (d.height + d.thickness) * z_scale};
      }
    }
    return range;
  }

  [[nodiscard]] float mesh(db::Coord v) const noexcept {
    return static_cast<float>(static_cast<double>(v) * scale);
  }

  /// False when the prism cap is reached (the box is left out).
  bool add_box(const db::Rect& area, std::optional<tech::TileType> type) {
    const db::Rect r = clip_rect(area, clip);
    if (r.x0 >= r.x1 || r.y0 >= r.y1) {
      return true;
    }
    if (prisms.size() >= options.limits.max_prisms) {
      truncated = true;
      return false;
    }
    const ZRange z = z_of(type);
    prisms.push_back(ColoredPrism{mesh(r.x0), mesh(r.y0), mesh(r.x1), mesh(r.y1), z.bottom, z.top, rgb});
    values.push_back(value_index);
    return true;
  }

  GeometryOptions options;
  double scale = 1.0;
  db::Rect clip;
  const tech::Technology* tech = nullptr;
  const db::CellDef* root = nullptr;
  std::optional<LayerStack> owned_stack;
  const LayerStack* stack = nullptr;
  float z_scale = 1.0F;  // z_factor
  ZRange range;          // times z_scale
  std::optional<db::CellDef> visited;  // the nets drawn so far
  std::optional<db::CellDef> net;      // the net being searched by add_net
  db::CellDef* target = nullptr;       // where the running search paints
  /// add_net_within's nets by seed (x, y, type).
  std::map<std::tuple<db::Coord, db::Coord, tech::TileType>, db::CellDef> kept;
  std::uint64_t visits = 0;
  bool truncated = false;
  std::vector<ColoredPrism> prisms;
  std::vector<std::size_t> values;
  Rgb rgb{};                    // of the net being added
  std::size_t value_index = 0;  // of the net being added
};

NetGeometry::NetGeometry(const MeshModel& mesh, const editor::EditorState& editor, const WindowState& window,
                         const GeometryOptions& options)
    : impl_(std::make_unique<Impl>(mesh, editor, window, options)) {}

NetGeometry::~NetGeometry() = default;
NetGeometry::NetGeometry(NetGeometry&&) noexcept = default;
NetGeometry& NetGeometry::operator=(NetGeometry&&) noexcept = default;

std::size_t NetGeometry::add_net(const NetSeed& seed, Rgb rgb, std::size_t value_index) {
  Impl& g = *impl_;
  if (g.root == nullptr || g.truncated || seed.type == tech::kSpace) {
    return 0;
  }
  const db::Rect area = seed_rect(seed.location);
  if (g.seen(area, seed.type)) {
    return 0;
  }
  g.rgb = rgb;
  g.value_index = value_index;
  const std::size_t before = g.prisms.size();
  g.net.emplace("(3d overlay net)", g.tech->plane_count());
  g.search(area, seed.type, *g.net);
  g.read_net();
  g.net.reset();
  return g.prisms.size() - before;
}

bool NetGeometry::add_region(const db::Rect& area, std::optional<tech::TileType> type, Rgb rgb,
                             std::size_t value_index) {
  Impl& g = *impl_;
  if (g.tech == nullptr) {
    return false;
  }
  g.rgb = rgb;
  g.value_index = value_index;
  const std::size_t before = g.prisms.size();
  return g.add_box(area, type) && g.prisms.size() > before;
}

std::size_t NetGeometry::add_net_within(const NetSeed& seed, const db::Rect& area, Rgb rgb, std::size_t value_index) {
  Impl& g = *impl_;
  if (g.root == nullptr || g.truncated || seed.type == tech::kSpace || area.x0 >= area.x1 || area.y0 >= area.y1) {
    return 0;
  }
  const db::CellDef& net = g.kept_net(seed);
  g.rgb = rgb;
  g.value_index = value_index;
  const std::size_t before = g.prisms.size();
  g.read_within(net, area);
  return g.prisms.size() - before;
}

MeshPoint NetGeometry::point(db::Point location, std::optional<tech::TileType> type) const {
  const Impl& g = *impl_;
  const auto centre = [&](db::Coord v) {
    return static_cast<float>((static_cast<double>(v) + 0.5) * g.scale);
  };
  if (g.tech == nullptr) {
    return MeshPoint{centre(location.x), centre(location.y), 0.0F};
  }
  const ZRange z = type ? g.z_of(type) : ZRange{g.range.top, g.range.top};
  return MeshPoint{centre(location.x), centre(location.y), (z.bottom + z.top) / 2.0F};
}

bool NetGeometry::truncated() const noexcept {
  return impl_->truncated;
}

bool NetGeometry::has_cell() const noexcept {
  return impl_->root != nullptr;
}

void NetGeometry::take_into(OverlayScene& scene) {
  scene.prisms = std::move(impl_->prisms);
  scene.prism_values = std::move(impl_->values);
  impl_->prisms.clear();
  impl_->values.clear();
  scene.truncated = scene.truncated || impl_->truncated;
}

std::optional<tech::TileType> layer_type(const tech::Technology& tech, const std::string& layer) {
  const bool numeric = std::all_of(layer.begin(), layer.end(), [](char c) { return c >= '0' && c <= '9'; });
  if (layer.empty() || numeric || layer == "space") {  // Magic's rnode writes type 0
    return std::nullopt;
  }
  const tech::Lookup<tech::TileType> found = tech.find_type(layer);
  if (!found.ok() || *found.id == tech::kSpace) {
    return std::nullopt;
  }
  return found.id;
}

void add_notice(OverlayScene& scene, const std::string& notice) {
  if (notice.empty()) {
    return;
  }
  scene.notice += scene.notice.empty() ? notice : " " + notice;
}

}  // namespace hefesto::view3d::overlay

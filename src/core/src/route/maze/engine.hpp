// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze engine's per-call state (capability router-maze; design D4,
// D11). One Engine is one route::maze::route call: it owns every plane,
// heap, stack, the point hash and the path records, so concurrent calls
// share nothing (D16). The member functions are Magic's mzrouter functions
// split by phase; each file names the Magic functions it ports:
//   setup.cpp     mzComputeDerivedParms, MZInitRoute, mzBuildHFR
//   blockage.cpp  mzPaintBlockType, mzBuildMaskDataBlocks,
//                 mzBuildFenceBlocks, mzExtendBlockBounds*,
//                 mzBuildDestAreaBlocks and the walk functions
//   start.cpp     MZAddStart, MZAddDest, mzMarkConnectedTiles, mzStart,
//                 mzExtendInitPath, mzAddInitialContacts
//   estimate_build.cpp  mzBuildEstimate (the estimate plane's paint)
//   extend.cpp    mzExtendRight/Left/Up/Down (one template)
//   contacts.cpp  mzExtendViaLRContacts/UDContacts, mzWalk*
//   search.cpp    mzSearch, mzAddPoint, mzBloomInit, mzExtendPath
//   paint_path.cpp MZCleanupPath, MZPaintPath, mzPaintContact
//
// Owner: MZ.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "hefesto/route/maze/types.hpp"
#include "route/maze/arith.hpp"
#include "route/maze/estimate.hpp"
#include "route/maze/heap.hpp"
#include "route/maze/strip_plane.hpp"

namespace hefesto::route::maze::detail {

/// Magic's TT_SUBCELL column.
inline constexpr std::size_t kSubcell = tech::kMaxTileTypes;

/// Extend codes (mzrouter.h EC_*).
enum ExtendCode : std::uint32_t {
  kEcRight = 1,
  kEcLeft = 2,
  kEcUp = 4,
  kEcDown = 8,
  kEcUdContacts = 16,
  kEcLrContacts = 32,
  kEcWalkRight = 64,
  kEcWalkLeft = 128,
  kEcWalkUp = 256,
  kEcWalkDown = 512,
  kEcWalkUdContact = 1024,
  kEcWalkLrContact = 2048,
  kEcComplete = 4096,
};
inline constexpr std::uint32_t kEcAllDirections = kEcRight | kEcLeft | kEcUp | kEcDown;

/// Where the path being extended came from (mzPathSource).
enum class Source : std::uint8_t { init, bloom, straight, downhill, walk };

using PathId = std::uint32_t;
inline constexpr PathId kNoPath = 0xffffffffU;

/// Magic's RoutePath. `orient` is 'H', 'V', 'O' or 'X' ('C', 'M', 'N' after
/// the close-contact fixes).
struct Path {
  db::Point point;
  std::uint32_t layer = 0;
  char orient = 'O';
  std::uint32_t extend = 0;
  Cost cost = 0;
  Cost togo = 0;
  PathId back = kNoPath;
};

/// Magic's RouteType with its blockage planes.
struct EngineType {
  tech::TileType type = tech::kSpace;
  bool active = true;
  bool contact = false;
  std::size_t index = 0;  // into Engine::layers_ or Engine::contacts_
  int width = 0;
  int length = 0;
  std::vector<int> spacing;  // kSubcell + 1 entries
  int eff_width = 0;
  std::vector<int> bloat_bot;
  std::vector<int> bloat_top;
  tech::PlaneMask planes = 0;
  StripPlane h{false};
  StripPlane v{true};
};

struct EngineLayer {
  std::size_t rt = 0;
  int h_cost = 1;
  int v_cost = 1;
  int jog_cost = 1;
  int hint_cost = 1;
  int over_cost = 1;
  tech::PlaneId plane = 0;
  std::vector<std::size_t> contacts;  // Magic's rl_contactL: reverse contact order
};

struct EngineContact {
  std::size_t rt = 0;
  std::size_t layer1 = 0;
  std::size_t layer2 = 0;
  int cost = 1;
};

/// The run's stop flags (SigInterruptPending and the memory limit).
struct StopState {
  bool interrupted = false;
  bool memory = false;
};

/// A walk region found while building the destination areas.
struct Walk {
  std::size_t rt = 0;
  db::Rect rect;
  tech::TileType label = kFree;
};

/// A sorted number line with -inf and +inf (mzNumLine.c).
class NumberLine {
 public:
  NumberLine() : entries_{db::kMinusInfinity, db::kInfinity} {}
  void insert(db::Coord x);
  /// mzNLGetContainingInterval: index i with entries[i] <= x < entries[i+1]
  /// (x itself when it is an entry).
  [[nodiscard]] std::size_t containing(db::Coord x) const;
  [[nodiscard]] db::Coord at(std::size_t i) const { return entries_[i]; }
  [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

 private:
  std::vector<db::Coord> entries_;
};

/// The key of the point hash (Magic's PointKey).
struct PointKey {
  db::Point p;
  std::uint32_t layer = 0;
  char orient = 0;
  friend bool operator==(const PointKey&, const PointKey&) = default;
};
struct PointKeyHash {
  std::size_t operator()(const PointKey& k) const noexcept;
};

class Engine {
 public:
  explicit Engine(const RouteRequest& request);
  RouteResult run();

  // --- Exposed for the unit tests (internal header) ---
  [[nodiscard]] const std::vector<EngineType>& route_types() const noexcept { return types_; }
  [[nodiscard]] const std::vector<EngineLayer>& layers() const noexcept { return layers_; }
  [[nodiscard]] const std::vector<std::size_t>& active_layers() const noexcept { return active_layers_; }
  [[nodiscard]] int context_radius() const noexcept { return context_radius_; }
  [[nodiscard]] int bounds_increment() const noexcept { return bounds_increment_; }
  [[nodiscard]] int max_walk_length() const noexcept { return max_walk_; }
  [[nodiscard]] const db::Rect& bounding_rect() const noexcept { return bounds_; }
  [[nodiscard]] const StripPlane& h_bounds() const noexcept { return h_bounds_; }
  [[nodiscard]] const EstimatePlane& estimate_plane() const noexcept { return estimate_; }
  [[nodiscard]] const NumberLine& x_align() const noexcept { return x_align_; }
  [[nodiscard]] const NumberLine& y_align() const noexcept { return y_align_; }
  [[nodiscard]] const std::vector<Path>& paths() const noexcept { return paths_; }

  // Phases run() calls; public so tests can stop between them.
  void init_route();
  void register_endpoints();
  /// MZRoute up to the search: start same-node, destination areas,
  /// estimate, initial paths. Returns false (with result_ set) to stop.
  bool prepare_search();
  void paint_block(const db::Rect& r, std::size_t type, const db::Rect& build_area, tech::TileType label);
  void extend_bounds(const db::Rect& r);
  void extend_bounds(db::Point p) { extend_bounds(db::Rect{p.x, p.y, p.x, p.y}); }
  void build_dest_area_blocks();
  void build_estimate();
  bool start_paths();

 private:
  // setup.cpp
  void load_style();
  void compute_derived();
  void compute_bloats();
  void compute_bounds_rect();
  void build_hint_planes();
  [[nodiscard]] int spacing_of(const EngineType& t, std::size_t u) const noexcept;

  // blockage.cpp
  [[nodiscard]] bool same_node_exempt(const db::Rect& r, std::size_t type, std::size_t rt_index) const;
  void build_mask_data_blocks(const db::Rect& build_area);
  void build_fence_blocks(const db::Rect& build_area);
  void generate_piece(const db::Rect& piece);
  bool dest_area_tile(const db::Rect& rect, tech::TileType type);
  void dest_walks(const db::Rect& rect, tech::TileType type, std::vector<Walk>& walks);
  void h_walks(std::size_t rt, const StripTile& tile, std::vector<Walk>& walks);
  void v_walks(std::size_t rt, const StripTile& tile, std::vector<Walk>& walks);
  void contact_walks(std::size_t rt, const StripTile& tile, bool lr, std::vector<Walk>& walks);
  void paint_both(EngineType& t, const db::Rect& r, tech::TileType label);
  void for_each_dest_tile(util::FunctionRef<bool(const db::Rect&, tech::TileType)> visit) const;

  // start.cpp
  void add_start(db::Point point, tech::TileType type);
  void add_dest(const db::Rect& rect, tech::TileType type);
  void mark_connected(const db::Rect& rect, tech::TileType type, int mode);
  void paint_dest_layers(const db::Rect& r, tech::TileType type);
  bool start_term(const StartTerm& term);
  bool init_path(PathId prev, std::size_t layer, db::Point p, Cost cost);
  bool initial_contacts(std::size_t layer, db::Point p);
  [[nodiscard]] bool find_start_point(std::size_t layer, const db::Rect& srect, db::Point& out) const;

  // extend.cpp
  template <int Dir>
  void extend(PathId path);
  template <int Dir>
  bool ensure_covered(std::size_t layer, db::Point org) ;

  // contacts.cpp
  void extend_via_contacts(PathId path, bool lr);
  void walk_straight(PathId path, int dir);
  void walk_contact(PathId path, bool lr);
  [[nodiscard]] Cost segment_cost(const Path& from, db::Point to, bool horizontal, bool overroute) const;
  [[nodiscard]] Cost hint_cost(std::size_t layer, db::Point a, db::Point b, bool horizontal) const;
  [[nodiscard]] std::uint32_t walk_code(tech::TileType label) const noexcept;

  // search.cpp
  void search();
  bool select_bloom();
  void move_window_paths();
  void extend_path(PathId path);
  void add_point(PathId prev, db::Point p, std::size_t layer, char orient, std::uint32_t extend, Cost cost);
  void dispatch(PathId id, PathId prev, char orient, std::size_t layer);
  void bloom_init(PathId path);
  [[nodiscard]] bool stopped() const noexcept { return stop_.interrupted || stop_.memory; }
  bool poll_cancel() noexcept;
  bool check_memory();
  void record_completion(const Path& p);

  // paint_path.cpp
  void cleanup_path(PathId head);
  void paint_path(PathId head);
  [[nodiscard]] std::size_t contact_between(const Path& a, const Path& b) const;
  int paint_contact(const Path& path, const Path& prev);
  void paint_type(tech::TileType type, const db::Rect& r, tech::PlaneMask planes);

  // estimate_build.cpp
  void paint_estimate_dests(StripPlane& plane) const;

  [[nodiscard]] bool layer_active(std::size_t layer) const noexcept { return types_[layers_[layer].rt].active; }
  [[nodiscard]] EngineType& layer_type(std::size_t layer) noexcept { return types_[layers_[layer].rt]; }
  [[nodiscard]] const EngineType& layer_type(std::size_t layer) const noexcept { return types_[layers_[layer].rt]; }
  void message(std::string_view code, std::string text);

  const RouteRequest& req_;
  const tech::Technology* tech_ = nullptr;
  bool magic_compat_ = true;
  RouteResult result_;

  std::vector<EngineType> types_;        // type order
  std::vector<EngineLayer> layers_;      // layer order
  std::vector<EngineContact> contacts_;  // contact order
  std::vector<std::size_t> active_layers_;  // active layer order (reverse)
  std::vector<std::size_t> active_types_;   // active type order (reverse)

  int context_radius_ = 0;
  int max_walk_ = 0;
  int bounds_increment_ = 0;
  db::Rect bounds_;
  db::Rect cell_bbox_;
  bool inside_fence_ = false;

  StripPlane h_bounds_{false};
  StripPlane v_bounds_{true};
  StripPlane h_hint_{false};
  StripPlane v_hint_{true};
  StripPlane h_fence_{false};
  StripPlane h_rotate_{false};
  StripPlane v_rotate_{true};
  std::vector<StripPlane> dest_planes_;  // per route layer (destination-area set)
  std::vector<std::size_t> dest_plane_order_;  // route layers by plane id
  std::vector<std::uint8_t> dest_subcells_;    // unused (no per-use marks needed)
  std::vector<StartTerm> start_terms_;  // Magic's list order (prepended)
  std::vector<std::pair<const db::CellUse*, db::Rect>> dest_uses_;
  bool first_start_ = true;
  std::unordered_map<std::uint64_t, int> tile_marks_;  // lookup only

  NumberLine x_align_;
  NumberLine y_align_;
  EstimatePlane estimate_;

  std::vector<Path> paths_;
  std::unordered_map<PointKey, PathId, PointKeyHash> hash_;  // lookup only
  MagicHeap max_togo_{true};
  MagicHeap min_cost_{false};
  MagicHeap min_adj_{false};
  MagicHeap complete_{false};
  std::vector<PathId> bloom_stack_;
  std::vector<PathId> straight_stack_;
  std::vector<PathId> downhill_stack_;
  std::vector<PathId> walk_stack_;
  Source source_ = Source::init;
  Cost min_initial_ = kCostMax;
  Cost initial_estimate_ = kCostMax;
  Cost w_initial_min_ = 0;
  Cost w_initial_max_ = 0;
  Cost window_min_ = 0;
  Cost window_max_ = 0;
  Cost bloom_max_ = 0;
  StopState stop_;
  std::size_t plane_bytes_ = 0;

  std::vector<db::Plane> result_planes_;
};

}  // namespace hefesto::route::maze::detail

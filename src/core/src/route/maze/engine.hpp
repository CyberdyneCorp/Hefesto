// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze engine's per-call state (capability router-maze; design D4,
// D11, D16). One Engine is one route::maze::route call: it owns every
// plane, heap, stack, the point hash and the path records, so concurrent
// calls share nothing. The member functions are Magic's mzrouter functions
// split by phase; each file names the Magic functions it ports:
//   setup.cpp      mzComputeDerivedParms, MZInitRoute, mzBuildHFR
//   blockage.cpp   mzPaintBlockType, mzBuildMaskDataBlocks,
//                  mzBuildFenceBlocks, mzExtendBlockBounds*
//   dest.cpp       mzBuildDestAreaBlocks and its walk functions
//   start.cpp      MZAddStart, MZAddDest, mzMarkConnectedTiles, mzStart,
//                  mzExtendInitPath, mzAddInitialContacts
//   estimate_build.cpp  mzBuildEstimate (painting the estimate plane)
//   extend.cpp     mzExtendRight/Left/Up/Down (one template)
//   contacts.cpp   mzExtendViaLRContacts/UDContacts, mzWalk*
//   search.cpp     MZRoute, mzSearch, mzAddPoint, mzBloomInit
//   enclosure.cpp  the walled-in destination check (no Magic counterpart)
//   paint_path.cpp MZCleanupPath, MZPaintPath, mzPaintContact
//
// Owner: MZ.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_set>
#include <vector>

#include "hefesto/route/maze/types.hpp"
#include "route/maze/arith.hpp"
#include "route/maze/estimate.hpp"
#include "route/maze/heap.hpp"
#include "route/maze/strip_plane.hpp"



namespace hefesto::route::maze::detail {

/// Magic's TT_SUBCELL column of the spacing tables.
inline constexpr std::size_t kSubcell = tech::kMaxTileTypes;
/// The largest width, length or spacing the engine takes from a style
/// (larger ones are capped, in both modes): a rescale saturates a distance
/// at INT_MAX (iroute's scaled_value), and the derived quantities (bloats,
/// 2 * contextRadius, 30 * pitch, the plane's halo) must fit an int. 2^25
/// is far above any real design rule.
inline constexpr int kMaxRouteDistance = 1 << 25;
static_assert(30LL * 2 * kMaxRouteDistance <= 2147483647LL, "30 * pitch must fit an int");

/// Approximate bytes of one plane tile (tile record and stitches) for the
/// search-memory account (Q-LEGACY-48).
inline constexpr std::size_t kPlaneTileBytes = 64;

/// Extend codes (mzrouter.h EC_*).
enum ExtendCode : std::uint32_t {
  kEcRight = 1,
  kEcLeft = 2,
  kEcUp = 4,
  kEcDown = 8,
  kEcUdContacts = 16,
  kEcLrContacts = 32,
  kEcAll = 63,
  kEcWalkRight = 64,
  kEcWalkLeft = 128,
  kEcWalkUp = 256,
  kEcWalkDown = 512,
  kEcWalkUdContact = 1024,
  kEcWalkLrContact = 2048,
  kEcComplete = 4096,
};
inline constexpr std::uint32_t kEcAllDirections = kEcRight | kEcLeft | kEcUp | kEcDown;

/// Reasons a point is interesting (mzInternal.h RC_*).
enum Reason : std::uint32_t {
  kRcJog = 1,
  kRcAlignOther = 2,
  kRcContact = 4,
  kRcAlignGoal = 8,
  kRcHint = 16,
  kRcRotBefore = 32,
  kRcRotInside = 64,
  kRcBounds = 128,
  kRcWalk = 256,
  kRcWalkUdc = 512,
  kRcWalkLrc = 1024,
  kRcDone = 2048,
};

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

/// One value per type column of the spacing tables (kSubcell last). Fixed
/// arrays, not vectors: an Engine sets up every route type on each call,
/// and the rows then need no allocation and their loops vectorize.
using SpacingRow = std::array<int, kSubcell + 1>;

/// Magic's RouteType with its two blockage planes.
struct EngineType {
  tech::TileType type = tech::kSpace;
  bool active = true;
  bool contact = false;
  std::size_t index = 0;  // into Engine::layers_ or Engine::contacts_
  int width = 0;
  int length = 0;
  SpacingRow spacing{};  // by type column, kSubcell last
  int eff_width = 0;
  SpacingRow bloat_bot{};
  SpacingRow bloat_top{};
  tech::PlaneMask planes = 0;  // DBTypePlaneMaskTbl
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

/// A start term (Magic's ColoredRect on mzStartTerms).
struct Term {
  db::Rect rect;
  tech::TileType type = tech::kSpace;
};

/// A walk region found while building the destination areas.
struct Walk {
  std::size_t rt = 0;
  db::Rect rect;
  tech::TileType label = kFree;
};

/// The previous contact of the kind being placed and the distance to the
/// last bend, from a path's ancestors (contacts.cpp).
struct ContactContext {
  db::Point last_pos{};  // where the last contact of that kind ends
  tech::TileType last_type = tech::kSpace;
  db::Coord bend = 0;
};

/// A sorted number line holding -inf and +inf (mzNumLine.c).
class NumberLine {
 public:
  NumberLine() : entries_{db::kMinusInfinity, db::kInfinity} {}
  void insert(db::Coord x);
  /// mzNLGetContainingInterval: the index i with entries[i] <= x <
  /// entries[i+1] (x itself when it is an entry).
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

/// Identity of a layout tile for the connected-tile marks (Magic's
/// ti_client): the definition, the plane and the tile's lower-left corner.
using TileKey = std::tuple<const void*, tech::PlaneId, db::Coord, db::Coord>;

/// Mark values of mzMarkConnectedTiles (MZ_EXPAND_*).
enum class Expand : std::uint8_t { none, start, dest };

/// What the walled-in destination check found (enclosure.cpp).
enum class Reach : std::uint8_t {
  enclosed,  // no path can reach a destination
  open,      // the destination's reach holds a start: never enclosed
  unknown,   // the reach left the generated blockage (or the check stopped)
};

template <bool Horizontal, bool Positive>
class DirExtender;

struct EngineTestAccess;  // tests/unit/route/maze
class EnclosureFlood;     // enclosure.cpp

class Engine {
  template <bool Horizontal, bool Positive>
  friend class DirExtender;
  friend struct EngineTestAccess;
  friend class EnclosureFlood;

 public:
  explicit Engine(const RouteRequest& request);
  RouteResult run();

  // --- Phases run() calls; public so the unit tests can stop between them.
  void init_route();
  void add_dest(const db::Rect& rect, tech::TileType type);
  void add_start(db::Point point, tech::TileType type);
  /// MZRoute up to the search. Returns false (with result_ set) to stop.
  bool prepare_search();
  /// mzSearch and the conversion of the best path.
  void search_and_convert();

  // --- Read access for the unit tests (internal header).
  [[nodiscard]] const std::vector<EngineType>& route_types() const noexcept { return types_; }
  [[nodiscard]] const std::vector<EngineLayer>& layers() const noexcept { return layers_; }
  [[nodiscard]] const std::vector<EngineContact>& contacts() const noexcept { return contacts_; }
  [[nodiscard]] const std::vector<std::size_t>& active_layers() const noexcept { return active_layers_; }
  [[nodiscard]] const std::vector<std::size_t>& active_types() const noexcept { return active_types_; }
  [[nodiscard]] int context_radius() const noexcept { return context_radius_; }
  [[nodiscard]] int bounds_increment() const noexcept { return bounds_increment_; }
  [[nodiscard]] int max_walk_length() const noexcept { return max_walk_; }
  [[nodiscard]] const db::Rect& bounding_rect() const noexcept { return bounds_; }
  [[nodiscard]] const StripPlane& h_bounds() const noexcept { return h_bounds_; }
  [[nodiscard]] const StripPlane& v_bounds() const noexcept { return v_bounds_; }
  [[nodiscard]] const StripPlane& dest_plane(std::size_t layer) const { return dest_planes_.at(layer); }
  [[nodiscard]] const EstimatePlane& estimate_plane() const noexcept { return estimate_; }
  [[nodiscard]] const NumberLine& x_align() const noexcept { return x_align_; }
  [[nodiscard]] const NumberLine& y_align() const noexcept { return y_align_; }
  [[nodiscard]] const std::vector<Path>& paths() const noexcept { return paths_; }
  [[nodiscard]] const std::vector<Term>& start_terms() const noexcept { return start_terms_; }
  [[nodiscard]] const RouteResult& result() const noexcept { return result_; }
  [[nodiscard]] Cost min_initial_cost() const noexcept { return min_initial_; }

  // --- Exposed building blocks (unit tests drive them directly).
  void paint_block(const db::Rect& r, std::size_t type_column, const db::Rect& build_area, tech::TileType label);
  [[nodiscard]] std::optional<tech::TileType> block_label(const EngineType& t, std::size_t type_column, db::Point ll,
                                                          tech::TileType label) const;
  void extend_bounds(const db::Rect& r);
  void extend_bounds(db::Point p) { extend_bounds(db::Rect{p.x, p.y, p.x, p.y}); }
  void extend_path(PathId path);
  PathId add_raw_path(const Path& p);

 private:
  // setup.cpp
  void load_style();
  void link_contacts();
  void compute_bloats();
  void compute_derived();
  void compute_bounds_rect();
  void build_hint_planes();

  // blockage.cpp
  [[nodiscard]] bool same_node_exempt(const EngineType& t, std::size_t type_column, db::Point ll) const;
  [[nodiscard]] bool contact_same_node_exempt(const EngineType& t, std::size_t type_column, db::Point ll) const;
  void paint_same_node_shape(EngineType& t, const db::Rect& r, std::size_t type_column, const db::Rect& build_area,
                             tech::TileType label);
  void build_mask_data_blocks(const db::Rect& build_area);
  void build_fence_blocks(const db::Rect& build_area);
  void generate_piece(const db::Rect& piece);
  void account_planes();

  // dest.cpp
  void build_dest_area_blocks();
  [[nodiscard]] std::vector<Term> dest_area_tiles() const;
  bool paint_dest_area(const Term& d);
  bool dest_walks(const Term& d, std::vector<Walk>& walks);
  void h_walks(std::size_t rt, const StripTile& tile, std::vector<Walk>& walks);
  void v_walks(std::size_t rt, const StripTile& tile, std::vector<Walk>& walks);
  void contact_walks(std::size_t rt, const StripTile& tile, bool lr, std::vector<Walk>& walks) const;
  [[nodiscard]] std::size_t active_type_of(tech::TileType type) const;

  // start.cpp
  void mark_connected(const db::Rect& rect, tech::TileType type, Expand mode);
  void mark_tile(const db::Rect& r, tech::TileType type, Expand mode, std::vector<Term>& stack);
  void paint_dest_layers(const db::Rect& r, tech::TileType type);
  void mark_dest_subcells(const db::Rect& rect);
  bool start_term(const Term& term);
  [[nodiscard]] std::size_t start_layer(tech::TileType type, bool exact) const;
  std::size_t start_contact_term(const Term& term, const db::Rect& srect, bool& ok);
  bool init_path(PathId prev, std::size_t layer, db::Point p, Cost cost);
  bool initial_contacts(std::size_t layer, db::Point p);
  [[nodiscard]] bool find_start_point(std::size_t layer, const db::Rect& srect, db::Point& out) const;
  [[nodiscard]] bool initial_lr_contact_fits(const StripTile& tile, db::Point p, const EngineType& c) const;

  // estimate_build.cpp
  void build_estimate();
  void paint_estimate_dests(StripPlane& plane) const;

  // extend.cpp (one template for the four directions)
  template <bool Horizontal, bool Positive>
  void extend(PathId path);

  // contacts.cpp
  void extend_via_contacts(PathId path, bool lr);
  [[nodiscard]] ContactContext make_contact_context(PathId path, bool lr) const;
  [[nodiscard]] bool contact_rejected(std::size_t contact, const ContactContext& ctx, const Path& path,
                                      bool lr) const;
  void walk_straight(PathId path, std::uint32_t code);
  void walk_contact(PathId path, bool lr);
  [[nodiscard]] Cost hint_cost(std::size_t layer, db::Point lo, db::Coord hi, bool horizontal) const;
  [[nodiscard]] static std::uint32_t walk_code(tech::TileType label) noexcept;

  // enclosure.cpp
  struct BlockageCopy {};
  /// A copy holding only what lazy blockage generation reads and paints.
  Engine(const Engine& owner, BlockageCopy);
  [[nodiscard]] Reach destination_reach(bool generate) const;
  void check_enclosure();

  // search.cpp
  void search();
  bool pop_stack(PathId& out);
  void process_popped(PathId id);
  bool select_bloom();
  void move_window_paths();
  void bloom_from_heaps();
  void add_point(PathId prev, db::Point p, std::size_t layer, char orient, std::uint32_t extend, Cost cost);
  void dispatch(PathId id, PathId prev, char orient, std::size_t layer, Cost togo);
  void bloom_init(PathId path);
  [[nodiscard]] bool interrupted() noexcept;
  bool check_memory();
  void check_generations();
  void record_limit_end();
  void stat_report();
  void report_completion(const Path& p);
  [[nodiscard]] StatsSnapshot snapshot() const;

  // paint_path.cpp
  void convert_path(PathId head);
  void cleanup_path(std::vector<Path>& chain);
  void cleanup_close_contacts(std::vector<Path>& chain, std::size_t i);
  void check_contact_pair(std::vector<Path>& chain, std::size_t i, std::size_t s);
  void cleanup_bend_checks(const std::vector<Path>& chain, std::size_t i);
  void report_bend(db::Point at, const Path& seg, const Path& contact_end, std::size_t contact, const char* kase);
  void paint_path(const std::vector<Path>& chain);
  [[nodiscard]] std::size_t contact_between(std::uint32_t layer, std::uint32_t prev_layer) const;
  int paint_contact(const Path& path, const Path& prev);
  void paint_result(tech::TileType type, const db::Rect& r, tech::PlaneId plane);
  void collect_paint();

  [[nodiscard]] bool layer_active(std::size_t layer) const noexcept { return types_[layers_[layer].rt].active; }
  [[nodiscard]] EngineType& layer_type(std::size_t layer) noexcept { return types_[layers_[layer].rt]; }
  [[nodiscard]] const EngineType& layer_type(std::size_t layer) const noexcept { return types_[layers_[layer].rt]; }
  [[nodiscard]] const EngineType& contact_type(std::size_t contact) const noexcept {
    return types_[contacts_[contact].rt];
  }
  [[nodiscard]] std::size_t other_layer(std::size_t contact, std::size_t layer) const noexcept {
    return contacts_[contact].layer1 == layer ? contacts_[contact].layer2 : contacts_[contact].layer1;
  }
  [[nodiscard]] bool connects(tech::TileType a, tech::TileType b) const;
  void message(std::string_view code, std::string text);
  [[nodiscard]] bool verbose(int level) const noexcept { return req_.style.verbosity >= level; }

  const RouteRequest& req_;
  const tech::Technology* tech_ = nullptr;
  bool magic_compat_ = true;
  RouteResult result_;

  std::vector<EngineType> types_;           // type order
  std::vector<EngineLayer> layers_;         // layer order
  std::vector<EngineContact> contacts_;     // contact order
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
  std::vector<StripPlane> dest_planes_;        // per route layer (the destination-area cell)
  std::vector<std::size_t> dest_plane_order_;  // route layers by plane id
  std::vector<Term> start_terms_;              // Magic's list order (prepended)
  std::unordered_set<const db::CellUse*> dest_uses_;  // lookup only
  std::map<TileKey, Expand> tile_marks_;       // lookup only

  NumberLine x_align_;
  NumberLine y_align_;
  EstimatePlane estimate_;

  std::vector<Path> paths_;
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

  // Statistics (Magic's mz* counters).
  std::int64_t blooms_ = 0;
  std::int64_t outside_blooms_ = 0;
  std::int64_t complete_count_ = 0;
  std::int64_t paths_gened_ = 0;
  std::int64_t paths_processed_ = 0;
  std::int64_t block_gen_calls_ = 0;
  double block_gen_area_ = 0.0;

  // Run control.
  bool cancelled_ = false;
  bool memory_hit_ = false;
  bool generation_hit_ = false;  // Q-LEGACY-153
  std::size_t plane_bytes_ = 0;
  std::size_t estimate_bytes_ = 0;

  // The walled-in destination check (Q-LEGACY-130).
  std::size_t initial_paths_ = 0;          // path records before the first bloom
  std::int64_t next_enclosure_check_ = 0;  // bloom count of the next check
  bool destination_open_ = false;          // a check found a start: stop checking

  std::vector<db::Plane> result_planes_;

  // --- round 5 MZPERF
  /// The point hash (Magic's mzPointHash) the search uses.
  PointIndex<PointKey, PointKeyMix> points_;

  // --- round 5 AGENT
  // setup.cpp: the automatic bounds increment (Q-LEGACY-146).
  [[nodiscard]] int automatic_bounds_increment() const;
};

}  // namespace hefesto::route::maze::detail

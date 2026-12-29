// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the maze engine (capability router-maze "Maze
// search safety and limits", "Maze router engine interface";
// hefesto-testing-strategy "Parser fuzzing"; m10-plot-route design D20,
// tasks.md 10.6). The input is a crafted style and layout:
//
//   <body of an mzrouter section>
//   %%
//   paint <type> x0 y0 x1 y1       paint into the root cell (also fence,
//                                  magnet, rotate)
//   start <type> x y               a start term
//   dest <type> x0 y0 x1 y1        a destination area
//   param <name> <value>           bloom, window, rate, bounds, walk,
//                                  expand, estimate, verbosity
//
// The technology is tests/data/wiring/wire.tech with that mzrouter section,
// loaded and derived (DRC widths and spacings) in both magic-compat
// settings. Coordinates are clamped to [-kSpan, kSpan] and every search is
// bounded by a bloom limit of at most kMaxBlooms, a search memory of
// kMemory bytes and at most kMaxGenerations lazy blockage generations
// (Q-LEGACY-153: one bloom of a style with a huge hCost and vCost 1 walked
// straight across the plane, nightly run 52043769485), so an input never
// runs long. The route must not crash, and
// its result must be consistent: a path exactly when a path was found, and
// result paint inside the usable plane.
//
// Owner: MZ.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>

#include "fuzz_common.hpp"
#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/drc/rules/style.hpp"
#include "hefesto/lef/tech/lifecycle.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/route/maze/route.hpp"
#include "hefesto/route/tech/styles.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/tech/technology.hpp"

namespace {

namespace maze = hefesto::route::maze;
namespace db = hefesto::db;
namespace tech = hefesto::tech;

constexpr db::Coord kSpan = 400;
constexpr int kMaxBlooms = 300;
constexpr std::size_t kMemory = std::size_t{32} << 20;
constexpr std::int64_t kMaxGenerations = std::int64_t{1} << 13;
constexpr std::size_t kMaxTerms = 8;

const std::string& base_tech() {
  static const std::string text = hefesto::fuzz::source_file("tests/data/wiring/wire.tech");
  return text;
}

db::Coord clamp(long long v) {
  return static_cast<db::Coord>(std::clamp<long long>(v, -kSpan, kSpan));
}

struct Input {
  std::string mzrouter;
  std::string layout;
};

Input split(std::string_view text) {
  const auto at = text.find("\n%%");
  if (at == std::string_view::npos) {
    return Input{std::string(text), {}};
  }
  const auto rest = text.find('\n', at + 1);
  return Input{std::string(text.substr(0, at)), rest == std::string_view::npos ? "" : std::string(text.substr(rest))};
}

std::shared_ptr<const tech::Technology> load(const std::string& mzrouter, bool compat) {
  hefesto::platform::MemoryFileSystem fs;
  hefesto::diag::NullSink sink;
  tech::LoadOptions options;
  options.magic_compat = compat;
  auto loaded = tech::load_technology_text(base_tech() + "\nmzrouter\n" + mzrouter + "\nend\n", "/fuzz/wire.tech",
                                           fs, options, sink);
  return loaded.ok() ? loaded.value() : nullptr;
}

const hefesto::route::MazeStyle* pick_style(const hefesto::route::MazeStyles& styles) {
  const hefesto::route::MazeStyle* style = hefesto::route::find_style(styles, "irouter");
  if (style == nullptr && !styles.styles.empty()) {
    style = &styles.styles.front();
  }
  return style;
}

db::Rect read_rect(std::istringstream& in) {
  long long x0 = 0;
  long long y0 = 0;
  long long x1 = 0;
  long long y1 = 0;
  in >> x0 >> y0 >> x1 >> y1;
  return db::Rect{clamp(std::min(x0, x1)), clamp(std::min(y0, y1)), clamp(std::max(x0, x1)),
                  clamp(std::max(y0, y1))};
}

void set_param(hefesto::route::MazeStyle& style, const std::string& name, long long value) {
  const int v = static_cast<int>(std::clamp<long long>(value, -1000000, 1000000));
  if (name == "bloom") {
    style.bloom_limit = v;
  } else if (name == "window") {
    style.window_width = v;
  } else if (name == "rate") {
    style.window_rate = v;
  } else if (name == "bounds") {
    style.bounds_increment = v;
  } else if (name == "walk") {
    style.max_walk_length = v;
  } else if (name == "expand") {
    style.expand_endpoints = v != 0;
  } else if (name == "estimate") {
    style.estimate = v != 0;
  } else if (name == "verbosity") {
    style.verbosity = std::clamp(v, 0, 2);
  }
}

// One layout line; lines naming an unknown type are ignored.
void apply_line(const std::string& line, const tech::Technology& t, db::CellDef& root, maze::RouteRequest& req) {
  std::istringstream in(line);
  std::string verb;
  std::string name;
  in >> verb >> name;
  if (verb == "param") {
    long long value = 0;
    in >> value;
    set_param(req.style, name, value);
    return;
  }
  const auto found = t.find_type(name);
  if (!found.ok()) {
    return;
  }
  const tech::TileType type = *found.id;
  if (verb == "paint") {
    (void)db::paint(root, t, read_rect(in), type);
  } else if (verb == "start" && req.starts.size() < kMaxTerms) {
    long long x = 0;
    long long y = 0;
    in >> x >> y;
    req.starts.push_back(maze::StartTerm{{clamp(x), clamp(y)}, type});
  } else if (verb == "dest" && req.dests.size() < kMaxTerms) {
    req.dests.push_back(maze::DestArea{read_rect(in), type});
  }
}

void check(const maze::RouteResult& result) {
  const bool found = result.code == maze::ResultCode::success || result.code == maze::ResultCode::best_before_interrupt;
  if (found == result.path.empty()) {
    std::abort();
  }
  for (const maze::PaintRect& p : result.paint) {
    if (p.rect.is_null() || !db::in_usable_plane(p.rect)) {
      std::abort();
    }
  }
}

void route_once(const Input& input, bool compat) {
  const auto t = load(input.mzrouter, compat);
  if (t == nullptr) {
    return;
  }
  hefesto::diag::NullSink sink;
  const hefesto::compat::CompatSettings settings{compat};
  const hefesto::drc::LoadedRules rules = hefesto::drc::read_rules(*t, settings, sink);
  const hefesto::lef::LayerTable table = hefesto::lef::read_layer_section(*t, rules.rules.get(), settings, sink);
  hefesto::route::MazeStyles styles = t->maze_styles();
  hefesto::route::derive_after_load(styles, *t, rules.rules.get(), table, compat, sink);
  const hefesto::route::MazeStyle* style = pick_style(styles);
  if (style == nullptr) {
    return;
  }
  db::CellDef root("top", t->plane_count());
  maze::RouteRequest req;
  req.style = *style;
  std::istringstream lines(input.layout);
  std::string line;
  while (std::getline(lines, line)) {
    apply_line(line, *t, root, req);
  }
  if (req.style.bloom_limit <= 0 || req.style.bloom_limit > kMaxBlooms) {
    req.style.bloom_limit = kMaxBlooms;
  }
  req.layout.root = &root;
  req.layout.technology = t.get();
  req.controls.magic_compat = compat;
  req.controls.search_memory_limit = kMemory;
  req.controls.blockage_generation_limit = kMaxGenerations;
  const maze::RouteResult result = maze::route(req);
  check(result);
  db::CellDef target("target", t->plane_count());
  (void)maze::copy_result(result, *t, db::kIdentity, target);
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const Input input = split(hefesto::fuzz::as_text(data, size));
  for (const bool compat : {true, false}) {
    route_once(input, compat);
  }
  return 0;
}

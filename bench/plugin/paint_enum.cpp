// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Paint enumeration benchmark (openspec/changes/m13-plugins task 4.5,
// design D16, D23; Q-PLUGIN-1, Q-PLUGIN-28): one cell with N metal1 tiles
// (default 10^7), enumerated three ways, each the best of R runs:
//   core     db::Plane::enumerate over the metal1 plane (the core's walk)
//   c_abi    snapshot_paint_begin + paint_iter_next through the host table
//            (batches of B rectangles), as a C plugin does
//   wrapper  hf::Snapshot::paint + PaintIter::batches (hefesto/plugin.hpp)
// Targets: c_abi <= 1.15 x core, wrapper <= 1.02 x c_abi. Every leg sums the
// rectangles' coordinates, and the sums must agree. Prints one JSON object;
// with --gate the exit status is 1 when a target is missed.
//
//   hefesto-bench-plugin-paint [--tiles N] [--batch B] [--runs R] [--gate]
//
// Owner: IO (m13-plugins design D3; the plugin-bench job of perf.yml is PERF's).

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/plugin.hpp"
#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/io/handles.hpp"
#include "hefesto/plugin/snapshot/snapshot.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/line.hpp"

namespace {

namespace db = hefesto::db;
namespace plugin = hefesto::plugin;

constexpr std::string_view kTech = R"(tech
format 35
benchplugin
end
planes
metal1,m1
end
types
metal1 metal1,m1
end
contact
end
styles
styletype mos
end
compose
end
connect
end
cifoutput
end
cifinput
end
drc
end
extract
end
)";

struct Options {
  std::uint64_t tiles = 10'000'000;
  std::uint32_t batch = 4096;
  int runs = 5;
  bool gate = false;
};

Options parse(int argc, char** argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    const std::string_view a = argv[i];  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    const char* next = i + 1 < argc ? argv[i + 1] : "0";  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    if (a == "--tiles") {
      o.tiles = std::strtoull(next, nullptr, 10);
      ++i;
    } else if (a == "--batch") {
      o.batch = static_cast<std::uint32_t>(std::strtoul(next, nullptr, 10));
      ++i;
    } else if (a == "--runs") {
      o.runs = std::atoi(next);
      ++i;
    } else if (a == "--gate") {
      o.gate = true;
    }
  }
  o.batch = std::max<std::uint32_t>(o.batch, 1);
  o.runs = std::max(o.runs, 1);
  return o;
}

/// Best wall time in seconds of `runs` calls; `sum` gets the last checksum.
double best_of(int runs, const std::function<std::int64_t()>& leg, std::int64_t& sum) {
  double best = 1e300;
  for (int r = 0; r < runs; ++r) {
    const auto start = std::chrono::steady_clock::now();
    sum = leg();
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    best = std::min(best, took.count());
  }
  return best;
}

class Bench {
 public:
  explicit Bench(const Options& options) : options_(options) {
    (void)hefesto::cmd::register_all_commands(registry_);
    dispatcher_ = std::make_unique<hefesto::cmd::Dispatcher>(registry_, services_.view(), project_, script_);
    dispatcher_->set_editor(&editor_);
    (void)services_.files().create_directories("/work");
    editor_.cell_session.host = hefesto::cell::make_memory_file_host(services_.files(), "/work");
    (void)services_.files().write_atomic("/work/b.tech", kTech);
    for (const char* line : {"tech load /work/b.tech -noprompt", "cellname create big"}) {
      (void)hefesto::ui::run_command_line(*dispatcher_, line, hefesto::cmd::Origin::script);
    }
    def_ = editor_.cells.find("big");
    const auto type = editor_.technology->find_type("metal1");
    metal1_ = *type.id;
    plane_ = *editor_.technology->home_plane(metal1_);
  }

  // N disjoint 10x10 squares on a 20-unit pitch, row by row.
  void paint() {
    const db::PaintRow row = db::paint_row(*editor_.technology, plane_, metal1_);
    const auto side = static_cast<std::uint64_t>(std::max(1.0, std::ceil(std::sqrt(static_cast<double>(options_.tiles)))));
    db::Plane& plane = def_->plane(plane_);
    for (std::uint64_t i = 0; i < options_.tiles; ++i) {
      const auto x = static_cast<db::Coord>((i % side) * 20);
      const auto y = static_cast<db::Coord>((i / side) * 20);
      (void)plane.paint(db::Rect{x, y, x + 10, y + 10}, row);
    }
  }

  std::int64_t core() const {
    std::int64_t sum = 0;
    def_->plane(plane_).enumerate(db::Rect{-db::kInfinity, -db::kInfinity, db::kInfinity, db::kInfinity},
                                  hefesto::tech::TypeMask::of(metal1_), [&sum](const db::TileView& t) {
                                    sum += t.area.x0 + t.area.y0 + t.area.x1 + t.area.y1;
                                    return true;
                                  });
    return sum;
  }

  void open_snapshot() {
    snapshot_ = std::make_unique<hf_snapshot_s>();
    snapshot_->snapshot = plugin::snapshot::take(editor_, def_);
    slot_.id = "org.example.bench";
    slot_.version = "1.0.0";
    slot_.prefix = "bench";
    slot_.state = plugin::abi::SlotState::active;
    slot_.granted = plugin::perm::PermissionSet::all_fixed();
    (void)plugin::abi::make_host_table(slot_);
  }

  std::int64_t c_abi() {
    const hf_host_api& host = slot_.host_api;
    hf_paint_iter iter = nullptr;
    const hf_cell cell = plugin::io::cell_handle(*snapshot_->snapshot.data().root);
    (void)host.snapshot_paint_begin(slot_.ctx(), snapshot_.get(), cell, hf_str{"metal1", 6}, nullptr, &iter);
    std::vector<hf_rect> buffer(options_.batch);
    buffer[0].struct_size = sizeof(hf_rect);
    std::int64_t sum = 0;
    std::uint32_t n = 0;
    while (host.paint_iter_next(slot_.ctx(), iter, buffer.data(), options_.batch, &n) == HF_OK && n > 0) {
      for (std::uint32_t i = 0; i < n; ++i) {
        sum += buffer[i].x0 + buffer[i].y0 + buffer[i].x1 + buffer[i].y1;
      }
    }
    (void)host.release(slot_.ctx(), iter);
    return sum;
  }

  std::int64_t wrapper() {
    const hf::Snapshot snap(&slot_.host_api, slot_.ctx(), snapshot_.get(), false);
    const hf_cell cell = plugin::io::cell_handle(*snapshot_->snapshot.data().root);
    auto iter = snap.paint(cell, "metal1");
    std::vector<hf_rect> buffer(options_.batch);
    std::int64_t sum = 0;
    for (const std::span<hf_rect> batch : iter.value().batches(buffer)) {
      for (const hf_rect& r : batch) {
        sum += r.x0 + r.y0 + r.x1 + r.y1;
      }
    }
    return sum;
  }

 private:
  Options options_;
  hefesto::platform::PortableServices services_{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project_;
  hefesto::cmd::ScriptSession script_{project_};
  hefesto::cmd::CommandRegistry registry_;
  hefesto::editor::EditorState editor_;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher_;
  db::CellDef* def_ = nullptr;
  hefesto::tech::TileType metal1_ = 0;
  hefesto::tech::PlaneId plane_ = 0;
  plugin::abi::PluginSlot slot_;
  std::unique_ptr<hf_snapshot_s> snapshot_;
};

}  // namespace

int main(int argc, char** argv) {
  const Options options = parse(argc, argv);
  Bench bench{options};
  const auto paint_start = std::chrono::steady_clock::now();
  bench.paint();
  const std::chrono::duration<double> paint_took = std::chrono::steady_clock::now() - paint_start;
  const auto take_start = std::chrono::steady_clock::now();
  bench.open_snapshot();
  const std::chrono::duration<double> take_took = std::chrono::steady_clock::now() - take_start;

  std::int64_t core_sum = 0;
  std::int64_t abi_sum = 0;
  std::int64_t wrapper_sum = 0;
  const double core = best_of(options.runs, [&] { return bench.core(); }, core_sum);
  const double abi = best_of(options.runs, [&] { return bench.c_abi(); }, abi_sum);
  const double wrap = best_of(options.runs, [&] { return bench.wrapper(); }, wrapper_sum);
  const double abi_ratio = abi / core;
  const double wrapper_ratio = wrap / abi;
  const bool sums_agree = core_sum == abi_sum && abi_sum == wrapper_sum;
  const bool pass = sums_agree && abi_ratio <= 1.15 && wrapper_ratio <= 1.02;
  std::printf(
      "{\"tiles\": %llu, \"batch\": %u, \"runs\": %d, \"paint_s\": %.3f, \"snapshot_take_s\": %.3f, "
      "\"core_s\": %.6f, \"c_abi_s\": %.6f, \"wrapper_s\": %.6f, \"c_abi_over_core\": %.4f, "
      "\"wrapper_over_c_abi\": %.4f, \"targets\": {\"c_abi_over_core\": 1.15, \"wrapper_over_c_abi\": 1.02}, "
      "\"sums_agree\": %s, \"pass\": %s}\n",
      static_cast<unsigned long long>(options.tiles), options.batch, options.runs, paint_took.count(),
      take_took.count(), core, abi, wrap, abi_ratio, wrapper_ratio, sums_agree ? "true" : "false",
      pass ? "true" : "false");
  return options.gate && !pass ? 1 : 0;
}

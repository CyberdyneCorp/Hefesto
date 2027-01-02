// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sky130 tiled fill flow (design D6, D13; tasks.md 5.1-5.3). The steps
// are those of the generate_fill.tcl that open_pdks generate_fill.py (GDS
// input) and generate_fill_mag.py (`.mag` input) write and run in Magic,
// run here as the same commands in private sessions (session.hpp):
// - the preamble (grid, box, `gds rescale false`, `gds drccheck no`, `gds
//   read`, `load <top> -dereference`, `cif ostyle wafflefill(tiled)`) and
//   the extent (`FIXED_BBOX`, else the top cell's box) in every session;
// - per tile: the box grown by the halo, `flatten -dobox -nolabels`, the
//   COMMENT box painted, `gds write` of the tile into the TileStore (memory,
//   spilled to the project cache past 512 MiB, Q-TAPEOUT-47), the cell
//   deleted. Tiles are independent: worker k processes tiles taken from one
//   counter in its own session; every tile file has its fixed name, so the
//   output does not depend on the thread count or the schedule;
// - the assembly in the first session: each tile a read-only abstract
//   (`gds readonly true`, COMMENT, FIXED_BBOX, GDS_FILE, GDS_START 0),
//   instanced at the origin in `<top>_fill_pattern`, written with
//   hierarchical and array generation off and compression level 9.
// The `puts` lines, the generated script, the temporary files and the
// multi-process mode of the reference are host mechanics (spec "In-process
// execution on every platform"). gds_layers = "x28" remaps each tile
// stream before the assembly copies it (Q-TAPEOUT-9).
// Ported from open_pdks @ c6df28c1 sky130/custom/scripts/generate_fill.py
// (lines 180-376) and generate_fill_mag.py; open_pdks is Apache-2.0
// (THIRD_PARTY_NOTICES.md).
//
// Owner: SKYFILL.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "hefesto/cell/mag_io.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"
#include "hefesto/tapeout/fill/sky130/tile_store.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"
#include "hefesto/tapeout/fill/sky130/tiled.hpp"
#include "tapeout/fill/sky130/export.hpp"
#include "tapeout/fill/sky130/session.hpp"

namespace hefesto::tapeout::fill {

namespace {

using sky130_detail::FillSession;

/// What every session of one run reads.
struct FlowInputs {
  platform::Path layout;       // the file the sessions read
  platform::Path anchor;       // the user's layout: the output folder's rule
  bool mag = false;            // generate_fill_mag.py's steps
  platform::Path tech_file;    // the private sessions' technology
  std::string top;             // the top cell (the layout's stem)
  std::string style;           // wafflefill(tiled)
  std::string comment;         // COMMENT (GDS tech) or comment (.mag)
  Nm tile = 0;
  Nm halo = 0;
};

/// The tile loop's numbers, read from the first session.
struct Grid {
  db::Coord step = 0;
  db::Rect extent;
  std::vector<Tile> tiles;
};

std::vector<std::string> words(const std::string& text) {
  std::istringstream in(text);
  std::vector<std::string> out;
  for (std::string w; in >> w;) {
    out.push_back(w);
  }
  return out;
}

std::vector<std::string> box_words(const db::Rect& r) {
  return {"values", std::to_string(r.x0), std::to_string(r.y0), std::to_string(r.x1), std::to_string(r.y1)};
}

bool is_mag(const platform::Path& path) {
  const std::string name = path.filename().string();
  const auto ends = [&](std::string_view e) {
    return name.size() > e.size() && name.compare(name.size() - e.size(), e.size(), e) == 0;
  };
  return ends(".mag") || ends(".mag.gz");
}

// The layout's path without its extensions (`load` takes the cell's path).
platform::Path cell_path(const platform::Path& layout) {
  return layout.parent_path() / layout_stem(layout);
}

std::string tile_name(const std::string& top, const Tile& t) {
  return top + "_fill_pattern_" + std::to_string(t.x) + "_" + std::to_string(t.y);
}

// The reference's preamble up to `cif ostyle`, in one session. The `.mag`
// form starts with the `scalegrid 1 2` of the PDK's magicrc, which
// generate_fill_mag.py runs Magic with (`-rcfile <variant>.magicrc`); its
// other steps (DRC style, search paths, device scripts) do not reach the
// fill.
diag::Status preamble(FillSession& s, const FlowInputs& in) {
  using Step = std::pair<std::string, std::vector<std::string>>;
  std::vector<Step> steps;
  if (in.mag) {
    steps.push_back({"scalegrid", {"1", "2"}});
  }
  steps.push_back({"drc", {"off"}});
  steps.push_back({"crashbackups", {"stop"}});
  if (!in.mag) {
    steps.push_back({"locking", {"disable"}});
  }
  steps.push_back({"tech", {"unlock", "*"}});
  if (!in.mag) {
    steps.push_back({"scalegrid", {"1", "2"}});
  }
  steps.push_back({"snap", {"internal"}});
  steps.push_back({"box", {"values", "0", "0", "0", "0"}});
  steps.push_back({"box", {"size", um_text(in.tile), um_text(in.tile)}});
  for (auto& [name, args] : steps) {
    if (diag::Status ok = s.run(name, args); !ok.ok()) {
      return ok;
    }
  }
  return diag::Done{};
}

diag::Status read_layout(FillSession& s, const FlowInputs& in) {
  using Step = std::pair<std::string, std::vector<std::string>>;
  std::vector<Step> steps;
  if (!in.mag) {
    steps = {{"gds", {"rescale", "false"}}, {"gds", {"drccheck", "no"}}, {"gds", {"read", in.layout.string()}},
             {"load", {in.top, "-dereference"}}};
  } else {
    steps = {{"load", {cell_path(in.layout).string(), "-dereference"}}};
  }
  steps.push_back({"select", {"top", "cell"}});
  steps.push_back({"expand", {}});
  steps.push_back({"cif", {"ostyle", in.style}});
  for (auto& [name, args] : steps) {
    if (diag::Status ok = s.run(name, args); !ok.ok()) {
      return ok;
    }
  }
  return diag::Done{};
}

// One session ready for the tile loop; its step (the box after `box size`).
diag::Outcome<db::Coord> open_session(FillSession& s, const FlowInputs& in) {
  if (diag::Status ok = s.load_technology(in.tech_file); !ok.ok()) {
    return ok.error();
  }
  if (diag::Status ok = preamble(s, in); !ok.ok()) {
    return ok.error();
  }
  const std::optional<db::Rect> stepbox = s.editor().box;
  const db::Coord step = stepbox ? stepbox->x1 : 0;
  if (diag::Status ok = read_layout(s, in); !ok.ok()) {
    return ok.error();
  }
  return step;
}

// `select top cell; catch {box values {*}[property FIXED_BBOX]}`, then the
// box: the extent.
diag::Outcome<db::Rect> extent_of(FillSession& s) {
  if (diag::Status ok = s.run("select", {"top", "cell"}); !ok.ok()) {
    return ok.error();
  }
  if (std::optional<cmd::Value> fixed = s.try_run("property", {"FIXED_BBOX"})) {
    std::vector<std::string> args{"values"};
    for (std::string& w : words(fixed->to_string())) {
      args.push_back(std::move(w));
    }
    (void)s.try_run("box", std::move(args));
  }
  if (!s.editor().box) {
    return diag::make(codes::kFillWrite, "sky130 fill: the top cell has no extent.");
  }
  return *s.editor().box;
}

// The vendor abstracts a `.mag` layout holds (TAPEOUT-FILLGEN-005).
std::optional<diag::Diagnostic> vendor_warning(const editor::EditorState& editor, const FlowInputs& in) {
  if (!in.mag) {
    return std::nullopt;
  }
  std::vector<std::string> vendor;
  editor.cells.for_each([&](db::CellDef& def) {
    if (def.properties().find("GDS_FILE") != nullptr) {
      vendor.push_back(def.name());
    }
  });
  if (vendor.empty()) {
    return std::nullopt;
  }
  std::sort(vendor.begin(), vendor.end());
  std::string names;
  for (const std::string& n : vendor) {
    names += (names.empty() ? "" : ", ") + n;
  }
  return diag::make(codes::kVendorAbstract,
                    "The layout contains abstract views of vendor GDS (" + names +
                        "); implant and thick-oxide layers may be missing from their fill obstructions.");
}

class TiledFlow {
 public:
  TiledFlow(const FillRequest& request, TileStore& store, FlowInputs in)
      : request_(request), store_(store), in_(std::move(in)) {}

  diag::Outcome<FillResult> run() {
    if (diag::Status ok = gather_obstructions(); !ok.ok()) {
      return ok.error();
    }
    FillSession first(request_.host, store_);
    diag::Outcome<db::Coord> step = open_session(first, in_);
    if (!step.ok()) {
      return step.error();
    }
    diag::Outcome<Grid> grid = make_grid(first, step.value());
    if (!grid.ok()) {
      return grid.error();
    }
    grid_ = std::move(grid).value();
    if (diag::Status tiles = run_tiles(first); !tiles.ok()) {
      return tiles.error();
    }
    return finish(first);
  }

 private:
  // The obstructions of every layer in nanometres: the user's session
  // gives them in its internal units, the tile streams in their own.
  diag::Status gather_obstructions() {
    diag::Outcome<Obstructions> found = collect_obstructions(request_);
    if (!found.ok()) {
      return found.error();
    }
    const double nm = request_.session != nullptr ? sealring::place::nm_per_unit(*request_.session) : 1.0;
    const auto scaled = [nm](db::Coord v) { return static_cast<db::Coord>(std::llround(v * nm)); };
    for (const db::Rect& r : found.value().all_layers) {
      obstructions_nm_.push_back(db::Rect{scaled(r.x0), scaled(r.y0), scaled(r.x1), scaled(r.y1)});
    }
    return diag::Done{};
  }

  diag::Outcome<Grid> make_grid(FillSession& s, db::Coord step) {
    diag::Outcome<db::Rect> extent = extent_of(s);
    if (!extent.ok()) {
      return extent.error();
    }
    const db::Rect e = extent.value();
    const Limits& limits = request_.controls.limits;
    if (diag::Status cap = check_fill_tiles(e.x1 - e.x0, e.y1 - e.y0, step, limits); !cap.ok()) {
      return cap.error();
    }
    if (std::optional<diag::Diagnostic> w = origin_warning(e, request_.recipe->options.clamp)) {
      notes_.push_back(std::move(*w));
    }
    if (std::optional<diag::Diagnostic> w = vendor_warning(s.editor(), in_)) {
      notes_.push_back(std::move(*w));
    }
    return Grid{step, e, tile_grid(e, step, request_.recipe->options.clamp)};
  }

  [[nodiscard]] platform::Path tile_file(const Tile& t) const {
    return store_.folder() / (tile_name(in_.top, t) + ".gds");
  }

  // The per-tile steps of the reference, then the x/28 remap.
  diag::Status do_tile(FillSession& s, const Tile& t) {
    const std::string name = tile_name(in_.top, t);
    using Step = std::pair<std::string, std::vector<std::string>>;
    const std::vector<Step> steps{{"box", box_words(t.comment)},
                                  {"box", {"grow", "c", um_text(in_.halo)}},
                                  {"flatten", {"-dobox", "-nolabels", name}},
                                  {"load", {name}},
                                  {"property", {"GDS_FILE", ""}},
                                  {"select", {"top", "cell"}},
                                  {"erase", {in_.comment}},
                                  {"box", box_words(t.comment)},
                                  {"paint", {in_.comment}},
                                  {"gds", {"write", tile_file(t).string()}},
                                  {"load", {in_.top}},
                                  {"cellname", {"delete", name}}};
    for (const auto& [cmd, args] : steps) {
      if (diag::Status ok = s.run(cmd, args); !ok.ok()) {
        return ok;
      }
    }
    return edit_tile(t);
  }

  // The x/28 remap and the obstructions of every layer, on the tile stream.
  diag::Status edit_tile(const Tile& t) {
    const bool remap = effective_layers() == GdsLayers::x28;
    if (!remap && obstructions_nm_.empty()) {
      return diag::Done{};
    }
    diag::Outcome<std::string> data = store_.read(tile_file(t));
    if (!data.ok()) {
      return data.error();
    }
    std::string stream = std::move(data).value();
    if (remap) {
      (void)remap_gds_layers(stream, request_.recipe->x28_map);
    }
    (void)drop_obstructed(stream, obstructions_nm_);
    return store_.write_atomic(tile_file(t), stream);
  }

  [[nodiscard]] GdsLayers effective_layers() const { return request_.recipe->options.gds_layers; }

  [[nodiscard]] unsigned worker_count() const {
    return fill_worker_count(request_.controls.threads, grid_.tiles.size(), std::thread::hardware_concurrency());
  }

  [[nodiscard]] bool cancelled() {
    if (request_.controls.cancel != nullptr && request_.controls.cancel->load(std::memory_order_relaxed)) {
      cancelled_.store(true);
    }
    return cancelled_.load();
  }

  void record_error(std::size_t index, diag::Diagnostic error) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!error_ || index < error_index_) {
      error_index_ = index;
      error_ = std::move(error);
    }
    failed_.store(true);
  }

  void report() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++done_;
    if (request_.controls.progress) {
      request_.controls.progress(done_, grid_.tiles.size() + 1);
    }
  }

  // Takes tiles from the shared counter until none is left, the run is
  // cancelled or a tile failed.
  void work(FillSession& s) {
    for (std::size_t i = next_.fetch_add(1); i < grid_.tiles.size() && !cancelled() && !failed_.load();
         i = next_.fetch_add(1)) {
      if (diag::Status ok = do_tile(s, grid_.tiles[i]); !ok.ok()) {
        record_error(i, ok.error());
      }
      report();
    }
  }

  void helper() {
    FillSession s(request_.host, store_);
    diag::Outcome<db::Coord> opened = open_session(s, in_);
    if (!opened.ok()) {
      record_error(0, opened.error());
      return;
    }
    work(s);
  }

  diag::Status run_tiles(FillSession& first) {
    const unsigned workers = worker_count();
    std::vector<std::thread> pool;
    pool.reserve(workers - 1);
    for (unsigned i = 1; i < workers; ++i) {
      pool.emplace_back([this] { helper(); });
    }
    work(first);
    for (std::thread& t : pool) {
      t.join();
    }
    if (cancelled_.load()) {
      return diag::make(codes::kFillCancelled, "Fill generation was cancelled; the previous fill is unchanged.");
    }
    if (error_) {
      return std::move(*error_);
    }
    return diag::Done{};
  }

  // The assembly of the reference: abstracts, the pattern cell, the write.
  diag::Status assemble(FillSession& s, const platform::Path& output) {
    for (const auto& [cmd, args] : std::vector<std::pair<std::string, std::vector<std::string>>>{
             {"gds", {"readonly", "true"}}, {"gds", {"rescale", "false"}}}) {
      if (diag::Status ok = s.run(cmd, args); !ok.ok()) {
        return ok;
      }
    }
    for (const Tile& t : grid_.tiles) {
      if (diag::Status ok = abstract(s, t); !ok.ok()) {
        return ok;
      }
    }
    if (diag::Status ok = s.run("load", {in_.top + "_fill_pattern", "-silent"}); !ok.ok()) {
      return ok;
    }
    for (const Tile& t : grid_.tiles) {
      if (diag::Status ok = place(s, tile_name(in_.top, t)); !ok.ok()) {
        return ok;
      }
    }
    for (const auto& [cmd, args] : std::vector<std::pair<std::string, std::vector<std::string>>>{
             {"cif", {"*hier", "write", "disable"}},
             {"cif", {"*array", "write", "disable"}},
             {"gds", {"compress", "9"}},
             {"gds", {"write", output.string()}}}) {
      if (diag::Status ok = s.run(cmd, args); !ok.ok()) {
        return ok;
      }
    }
    return diag::Done{};
  }

  diag::Status abstract(FillSession& s, const Tile& t) {
    const db::Rect& b = t.fixed_bbox;
    const std::string box = std::to_string(b.x0) + " " + std::to_string(b.y0) + " " + std::to_string(b.x1) + " " +
                            std::to_string(b.y1);
    using Step = std::pair<std::string, std::vector<std::string>>;
    const std::vector<Step> steps{{"load", {tile_name(in_.top, t), "-silent"}},
                                  {"box", box_words(b)},
                                  {"paint", {in_.comment}},
                                  {"property", {"FIXED_BBOX", box}},
                                  {"property", {"GDS_FILE", tile_file(t).string()}},
                                  {"property", {"GDS_START", "0"}}};
    for (const auto& [cmd, args] : steps) {
      if (diag::Status ok = s.run(cmd, args); !ok.ok()) {
        return ok;
      }
    }
    return diag::Done{};
  }

  // `box values 0 0 0 0; getcell <tile> child 0 0`.
  static diag::Status place(FillSession& s, const std::string& tile) {
    if (diag::Status ok = s.run("box", {"values", "0", "0", "0", "0"}); !ok.ok()) {
      return ok;
    }
    return s.run("getcell", {tile, "child", "0", "0"});
  }

  [[nodiscard]] platform::Path output_path() const {
    platform::FileSystem& fs = request_.host.services->files;
    const platform::Path dir =
        request_.controls.output_dir ? *request_.controls.output_dir : output_folder(fs, in_.anchor);
    return dir / (in_.top + "_fill_pattern.gds.gz");
  }

  // -keep: the tile files beside the output, as the reference leaves them.
  diag::Status keep_tiles(const platform::Path& output) {
    platform::FileSystem& fs = request_.host.services->files;
    for (const Tile& t : grid_.tiles) {
      diag::Outcome<std::string> data = store_.read(tile_file(t));
      const diag::Status ok = data.ok() ? fs.write_atomic(output.parent_path() / tile_file(t).filename(), data.value())
                                        : diag::Status{data.error()};
      if (!ok.ok()) {
        return diag::make(codes::kFillWrite, "Cannot keep the tile file " + tile_file(t).filename().string() + ": " +
                                                 ok.error().text);
      }
    }
    return diag::Done{};
  }

  diag::Outcome<FillResult> finish(FillSession& s) {
    const platform::Path output = output_path();
    if (diag::Status ok = assemble(s, output); !ok.ok()) {
      return ok.error();
    }
    if (request_.controls.keep_tiles || request_.recipe->options.keep_tiles) {
      if (diag::Status ok = keep_tiles(output); !ok.ok()) {
        return ok.error();
      }
    }
    report();
    return result(output);
  }

  diag::Outcome<FillResult> result(const platform::Path& output) {
    FillResult out;
    out.plan.cell_name = in_.top + "_fill_pattern";
    out.plan.recipe_id = request_.recipe->id;
    out.plan.gds_file = output.string();
    diag::Outcome<std::vector<StructureSpan>> spans = written_spans(output);
    if (!spans.ok()) {
      return spans.error();
    }
    for (const Tile& t : grid_.tiles) {
      const std::string name = tile_name(in_.top, t);
      PlannedTile planned{name, t.comment, t.fixed_bbox, 0, 0};
      for (const StructureSpan& span : spans.value()) {
        if (span.name == name) {
          planned.gds_start = span.start;
          planned.gds_end = span.end;
        }
      }
      out.plan.tile_cells.push_back(name);
      out.plan.tiles.push_back(std::move(planned));
    }
    out.stats.tiles = grid_.tiles.size();
    out.notes = std::move(notes_);
    out.output = output;
    return out;
  }

  diag::Outcome<std::vector<StructureSpan>> written_spans(const platform::Path& output) {
    diag::Outcome<std::string> data = request_.host.services->files.read(output);
    if (!data.ok()) {
      return diag::make(codes::kFillWrite, "Cannot read back " + output.string() + ": " + data.error().text);
    }
    diag::Outcome<std::string> plain = cell::maybe_decompress(std::move(data).value());
    if (!plain.ok()) {
      return diag::make(codes::kFillWrite, "Cannot read back " + output.string() + ": " + plain.error().text);
    }
    return structure_spans(plain.value());
  }

  const FillRequest& request_;
  TileStore& store_;
  FlowInputs in_;
  Grid grid_;
  std::vector<diag::Diagnostic> notes_;
  std::vector<db::Rect> obstructions_nm_;
  std::atomic<std::size_t> next_{0};
  std::atomic<bool> cancelled_{false};
  std::atomic<bool> failed_{false};
  std::mutex mutex_;
  std::optional<diag::Diagnostic> error_;
  std::size_t error_index_ = 0;
  std::uint64_t done_ = 0;
};

// The recipe's technology file: `<variant>` substituted, beside the
// session's technology file (the PDK's libs.tech/magic folder).
platform::Path recipe_tech(const FillRequest& request) {
  const platform::Path session_tech{request.session->technology->file_name()};
  std::string name = request.recipe->tech;
  const std::string token = "<variant>";
  if (const std::size_t at = name.find(token); at != std::string::npos) {
    name.replace(at, token.size(), request.session->technology->name());
  }
  return session_tech.parent_path() / name;
}

diag::Status check_request(const FillRequest& request) {
  if (request.session == nullptr || request.recipe == nullptr || request.session->technology == nullptr) {
    return diag::make(codes::kNoRecipe, "sky130 fill: no session or recipe.");
  }
  if (request.host.registry == nullptr || request.host.services == nullptr) {
    return diag::make(codes::kFillWrite, "sky130 fill: no command host for the private sessions.");
  }
  if (!request.layout && request.top == nullptr) {
    return diag::make(codes::kNoRecipe, "sky130 fill: no layout and no top cell.");
  }
  return diag::Done{};
}

// The project cache of the tile streams (spec "In-process execution on
// every platform"): <project>/.hefesto/cache/tapeout-fill/, the project
// being the layout's folder.
platform::Path cache_folder(const platform::Path& layout) {
  platform::Path dir = layout.parent_path();
  if (dir.empty()) {
    dir = std::filesystem::current_path();
  }
  return std::filesystem::absolute(dir / ".hefesto" / "cache" / "tapeout-fill").lexically_normal();
}

FlowInputs inputs_for(const FillRequest& request, const platform::Path& layout, const platform::Path& anchor) {
  FlowInputs in;
  in.layout = layout;
  in.anchor = anchor;
  in.mag = is_mag(layout);
  in.tech_file = in.mag ? platform::Path{request.session->technology->file_name()} : recipe_tech(request);
  in.top = layout_stem(layout);
  in.style = request.recipe->style + "(" + request.recipe->variant + ")";
  in.comment = in.mag ? "comment" : "COMMENT";
  in.tile = request.recipe->tile;
  in.halo = request.recipe->halo;
  return in;
}

// The session's layout in the store: an edited `.mag` layout as `.mag`, as
// generate_fill_mag.py reads the saved one (Q-TAPEOUT-317); else as GDS, so
// the recipe's technology fills it on the recipe's layers (Q-TAPEOUT-346).
diag::Outcome<platform::Path> export_session(const FillRequest& request, TileStore& store) {
  if (!request.named_layout || !is_mag(*request.named_layout)) {
    return sky130_detail::export_stream(request, store);
  }
  diag::Outcome<std::vector<platform::Path>> files =
      sky130_detail::export_hierarchy(*request.session, *request.top, store);
  if (!files.ok()) {
    return files.error();
  }
  return files.value().front();
}

}  // namespace

diag::Outcome<FillResult> generate_tiled(const FillRequest& request) {
  if (diag::Status ok = check_request(request); !ok.ok()) {
    return ok.error();
  }
  platform::FileSystem& fs = request.host.services->files;
  const std::optional<platform::Path>& named = request.layout ? request.layout : request.named_layout;
  const platform::Path anchor = named ? *named : platform::Path{request.top->file_path()};
  TileStore store(fs, cache_folder(anchor), request.controls.limits.tile_spill_bytes);
  platform::Path layout = anchor;
  if (!request.layout) {
    diag::Outcome<platform::Path> exported = export_session(request, store);
    if (!exported.ok()) {
      return exported.error();
    }
    layout = exported.value();
  }
  return TiledFlow(request, store, inputs_for(request, layout, anchor)).run();
}

}  // namespace hefesto::tapeout::fill

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// generate_native() (design D8; tasks.md 8.1): the lattice fill of the IHP
// and gf180mcu-native recipes. The drawn layers, the keepouts and the
// blockage layers are read as the session's current output style writes them
// to GDS (density/style_layers.hpp, shared with the density rules), over
// the density boundary of the recipe's rule set; what obstructs every layer
// ("no fill over" uses, the seal ring band, reserved regions) comes from
// collect_obstructions(). A layer's density is the rule set's expression
// for it (drawn plus filler less slits), else its drawn layer.
//
// Owner: NATIVE.

#include "hefesto/tapeout/fill/native/native.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/rules.hpp"
#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"
#include "tapeout/fill/density/style_layers.hpp"

namespace hefesto::tapeout::fill {

namespace {

constexpr std::string_view kNoStyle = "MASK-GEN-002";
constexpr std::size_t kMaxShortfallNotes = 100;  // per layer; FillResult::shortfalls lists every window
constexpr double kGridSlack = 1e-6;              // of an internal unit, for sizes on the grid

bool cancelled(const RunControls& controls) {
  return controls.cancel != nullptr && controls.cancel->load(std::memory_order_relaxed);
}

diag::Diagnostic cancelled_error() {
  return diag::make(codes::kFillCancelled, "Fill generation was cancelled; the previous fill is unchanged.");
}

std::string gds_term(GdsPair gds) { return std::to_string(gds.layer) + "/" + std::to_string(gds.datatype); }

bool selects(const std::vector<LayerTerm>& terms, GdsPair gds) {
  return std::any_of(terms.begin(), terms.end(),
                     [&](const LayerTerm& t) { return !t.subtract && t.matches(gds.layer, gds.datatype); });
}

// Whether the recipe's blockage `gds` obstructs `layer`: one with the GDS
// layer number of a drawn layer (`8/23`) or named by a keepout blocks those
// layers only, any other (`160/0`) every layer.
bool names_blockage(const FillLayer& layer, GdsPair gds) {
  return (layer.drawn && layer.drawn->layer == gds.layer) ||
         std::any_of(layer.keepouts.begin(), layer.keepouts.end(), [&](const Keepout& k) { return k.gds == gds; });
}

bool blocks(const Recipe& recipe, const FillLayer& layer, GdsPair gds) {
  return names_blockage(layer, gds) || std::none_of(recipe.layers.begin(), recipe.layers.end(),
                                                    [&](const FillLayer& l) { return names_blockage(l, gds); });
}

// The boundary band of `planes`' shapes: what lies within `spacing` of both
// a shape and the space around it.
std::vector<db::Rect> edge_band(const mask::MaskPlane& shapes, const db::Rect& area, db::Coord spacing) {
  const auto grown = [&](const db::Rect& r) {
    return db::Rect{r.x0 - spacing, r.y0 - spacing, r.x1 + spacing, r.y1 + spacing};
  };
  mask::MaskPlane space;
  (void)space.paint(area);
  (void)space.subtract(shapes);
  mask::MaskPlane inside;  // farther than `spacing` from any space
  (void)inside.paint(grown(area));
  for (const db::Rect& r : space.solid_rects()) {
    (void)inside.erase(grown(r));
  }
  mask::MaskPlane band;
  for (const db::Rect& r : shapes.solid_rects()) {
    (void)band.paint(grown(r));
  }
  (void)band.subtract(inside);
  return band.solid_rects();
}

/// One layer of the run: its lattice in internal units and its density.
struct LayerJob {
  const FillLayer* layer = nullptr;
  db::Coord cell = 0;
  db::Coord pitch = 0;
  db::Coord spacing = 0;
  double minimum = 0.0;                 // the window minimum of the rule set, else the target
  detail::ResolvedExpression density;
};

class NativeFill {
 public:
  NativeFill(const FillRequest& request, const DrawnLayout& drawn, const Obstructions& obstructions,
             std::shared_ptr<const mask::OutputStyle> style)
      : request_(request), recipe_(*request.recipe), drawn_(*drawn.top), obstructions_(obstructions),
        layers_(*request.session, std::move(style), *drawn.top, request.host.magic_compat) {}

  diag::Outcome<FillResult> run() {
    if (diag::Status ok = prepare(); !ok.ok()) {
      return ok.error();
    }
    generate_planes();
    for (const LayerJob& job : jobs_) {
      if (diag::Status ok = fill_layer(job); !ok.ok()) {
        return ok.error();
      }
    }
    result_.plan.cell_name = request_.top->name() + "_fill";
    result_.plan.recipe_id = recipe_.id;
    result_.stats.shapes = result_.plan.shapes.size();
    return std::move(result_);
  }

 private:
  // ---- the region, the windows and the layers -----------------------------

  diag::Status prepare() {
    static const RuleSet kNoRules;
    const RuleSet& rules = request_.rules != nullptr ? *request_.rules : kNoRules;
    Boundary boundary =
        select_boundary(*request_.top, rules, [this](const BoundaryLayer& b) { return layers_.boundary_box(b); });
    region_ = boundary.box;
    if (region_.x1 <= region_.x0 || region_.y1 <= region_.y0) {
      return diag::make(codes::kNoRecipe, "fillgen: the layout is empty; there is nothing to fill.");
    }
    if (diag::Status ok = check_fill_windows(window_count(to_nm(region_.width()), to_nm(region_.height()),
                                                          recipe_.window, recipe_.step),
                                             request_.controls.limits);
        !ok.ok()) {
      return ok;
    }
    window_ = std::max<db::Coord>(up(recipe_.window), 1);
    const db::Coord step = std::max<db::Coord>(up(recipe_.step), 1);
    xs_ = axis_origins(region_.x0, region_.x1, window_, step, true);
    ys_ = axis_origins(region_.y0, region_.y1, window_, step, true);
    for (const FillLayer& layer : recipe_.layers) {
      if (diag::Status ok = add_job(layer, rules); !ok.ok()) {
        return ok;
      }
    }
    if (jobs_.empty()) {
      return diag::make(codes::kNoRecipe, "fillgen: the output style " + layers_.style().name +
                                              " writes no layer of recipe " + recipe_.id + ".");
    }
    result_.stats.windows = xs_.size() * ys_.size() * jobs_.size();
    return diag::Done{};
  }

  [[nodiscard]] Nm to_nm(std::int64_t internal) const { return layers_.units().to_nm(internal * layers_.units().scale); }
  // A length in internal units: spaces and windows round up, cells down.
  [[nodiscard]] db::Coord up(Nm nm) const {
    return static_cast<db::Coord>(std::ceil(static_cast<double>(nm) / layers_.units().nm_per_internal() - kGridSlack));
  }
  [[nodiscard]] db::Coord down(Nm nm) const {
    return static_cast<db::Coord>(std::floor(static_cast<double>(nm) / layers_.units().nm_per_internal() + kGridSlack));
  }

  [[nodiscard]] bool wanted(const FillLayer& layer) const {
    const auto& names = recipe_.options.layers;
    const bool asked = !layer.on_request || std::find(names.begin(), names.end(), layer.name) != names.end();
    std::vector<bool> found = layers_.none();
    return asked && layers_.select(layer.gds, found) && layers_.select(*layer.drawn, found) &&
           request_.session->technology->find_type(layer.paint_type.empty() ? layer.name : layer.paint_type).ok();
  }

  diag::Status add_job(const FillLayer& layer, const RuleSet& rules) {
    if (!layer.lattice || !layer.target || !layer.drawn || !wanted(layer)) {
      return diag::Done{};  // the variant lacks it (parse.cpp refuses a layer without a lattice)
    }
    LayerJob job;
    job.layer = &layer;
    job.cell = down(layer.lattice->cell);
    job.pitch = std::max(up(layer.lattice->pitch), job.cell);
    job.spacing = up(layer.lattice->drawn_spacing);
    if (job.cell < 1) {
      return diag::make(codes::kNoRecipe, "fillgen: the layout grid is coarser than the fill cell of " + layer.name + ".");
    }
    if (diag::Status ok = check_lattice_sites(layer.name, SiteGrid::site_count(region_, job.cell, job.pitch),
                                              request_.controls.limits);
        !ok.ok()) {
      return ok;
    }
    if (diag::Status ok = resolve_density(rules, job); !ok.ok()) {
      return ok;
    }
    jobs_.push_back(std::move(job));
    return diag::Done{};
  }

  // The density expression and the window minimum of a layer, from the
  // rules that measure its drawn layer.
  diag::Status resolve_density(const RuleSet& rules, LayerJob& job) const {
    std::string expression = gds_term(*job.layer->drawn);
    std::optional<double> minimum;
    bool found = false;
    for (const DensityRule& rule : rules.rules) {
      diag::Outcome<std::vector<LayerTerm>> terms = parse_layer_expression(rule.layer);
      if (!terms.ok()) {
        return terms.error();
      }
      if (rule.scope == RuleScope::region || !selects(terms.value(), *job.layer->drawn)) {
        continue;
      }
      expression = found ? expression : rule.layer;
      found = true;
      if (rule.scope == RuleScope::window && rule.min) {
        minimum = std::max(minimum.value_or(0.0), *rule.min);
      }
    }
    diag::Outcome<std::vector<LayerTerm>> terms = parse_layer_expression(expression);
    if (!terms.ok()) {
      return terms.error();
    }
    job.minimum = minimum.value_or(*job.layer->target);
    job.density.terms = std::move(terms).value();
    job.density.layers = resolve_terms(job.density.terms, layers_.style());
    return diag::Done{};
  }

  // ---- the layout's planes --------------------------------------------------

  // Everything the jobs read, generated once over the region and the widest
  // spacing around it.
  void generate_planes() {
    std::vector<bool> wanted = layers_.none();
    db::Coord halo = 0;
    for (const LayerJob& job : jobs_) {
      detail::StyleLayers::select(job.density, wanted);
      (void)layers_.select(*job.layer->drawn, wanted);
      halo = std::max(halo, job.spacing);
      for (const Keepout& k : job.layer->keepouts) {
        (void)layers_.select(k.gds, wanted);
        halo = std::max(halo, up(k.spacing));
      }
    }
    for (const std::string& name : recipe_.blockages) {
      if (const std::optional<GdsPair> gds = blockage(name)) {
        (void)layers_.select(*gds, wanted);
      }
    }
    const db::Rect all = db::include(drawn_.bbox(), region_);
    const auto low = [&](db::Coord edge, db::Coord limit) {
      return static_cast<db::Coord>(std::max<std::int64_t>(std::int64_t{edge} - halo, limit));
    };
    const auto high = [&](db::Coord edge, db::Coord limit) {
      return static_cast<db::Coord>(std::min<std::int64_t>(std::int64_t{edge} + halo, limit));
    };
    area_ = db::Rect{low(region_.x0, all.x0), low(region_.y0, all.y0), high(region_.x1, all.x1),
                     high(region_.y1, all.y1)};
    planes_ = layers_.generate(wanted, area_);
  }

  static std::optional<GdsPair> blockage(const std::string& name) {
    const diag::Outcome<std::vector<LayerTerm>> terms = parse_layer_expression(name);
    if (!terms.ok() || !terms.value().front().is_gds()) {
      return std::nullopt;
    }
    return GdsPair{terms.value().front().layer, terms.value().front().datatypes.front().low};
  }

  // What the layout writes on `gds`, in internal units.
  [[nodiscard]] mask::MaskPlane shapes_on(GdsPair gds) const {
    std::vector<bool> wanted = layers_.none();
    (void)layers_.select(gds, wanted);
    mask::MaskPlane out;
    for (std::size_t i = 0; i < wanted.size(); ++i) {
      if (!wanted[i] || planes_[i] == nullptr) {
        continue;
      }
      for (const db::Rect& r : planes_[i]->solid_rects()) {
        (void)out.paint(layers_.units().to_internal_outward(r));
      }
    }
    return out;
  }

  // ---- one layer ------------------------------------------------------------

  void block_all(SiteGrid& sites, const std::vector<db::Rect>& rects, db::Coord spacing) const {
    for (const db::Rect& r : rects) {
      sites.block(r, spacing);
    }
  }

  void block_layer(SiteGrid& sites, const LayerJob& job) const {
    block_all(sites, obstructions_.all_layers, 0);
    block_all(sites, shapes_on(*job.layer->drawn).solid_rects(), job.spacing);
    for (const Keepout& k : job.layer->keepouts) {
      const mask::MaskPlane shapes = shapes_on(k.gds);
      const db::Coord spacing = up(k.spacing);
      if (k.mode == KeepoutMode::edge) {
        block_all(sites, edge_band(shapes, area_, spacing), 0);
      } else {
        block_all(sites, shapes.solid_rects(), spacing);
      }
    }
    for (const std::string& name : recipe_.blockages) {
      if (const std::optional<GdsPair> gds = blockage(name); gds && blocks(recipe_, *job.layer, *gds)) {
        block_all(sites, shapes_on(*gds).solid_rects(), 0);
      }
    }
  }

  [[nodiscard]] AreaGrid drawn_areas(const LayerJob& job) const {
    const auto in_mask = [this](std::vector<db::Coord> lines) {
      for (db::Coord& v : lines) {
        v = static_cast<db::Coord>(v * layers_.units().scale);
      }
      return lines;
    };
    AreaGrid grid(in_mask(window_edges(xs_, window_, region_.x1)), in_mask(window_edges(ys_, window_, region_.y1)));
    mask::MaskPlane merged;
    merge_expression(job.density, planes_, merged);
    for (const db::TileView& t : merged.solid_tiles()) {
      grid.add(t);
    }
    grid.finish();
    return grid;
  }

  [[nodiscard]] db::Rect window_at(db::Coord x, db::Coord y) const {
    const auto end = [this](db::Coord v, db::Coord limit) {
      return static_cast<db::Coord>(std::min<std::int64_t>(std::int64_t{v} + window_, limit));
    };
    return db::Rect{x, y, end(x, region_.x1), end(y, region_.y1)};
  }

  [[nodiscard]] std::int64_t drawn_area(const AreaGrid& grid, const db::Rect& window) const {
    const double scale = static_cast<double>(layers_.units().scale);
    return static_cast<std::int64_t>(std::floor(grid.area(layers_.units().to_mask(window)) / (scale * scale)));
  }

  diag::Status fill_layer(const LayerJob& job) {
    SiteGrid sites(region_, job.cell, job.pitch);
    block_layer(sites, job);
    if (!job.layer->on.empty()) {
      if (const auto base = bases_.find(job.layer->on); base != bases_.end()) {
        sites.keep_on(base->second);
      }
    }
    const AreaGrid drawn = drawn_areas(job);
    if (diag::Status ok = fill_windows(job, drawn, sites); !ok.ok()) {
      return ok;
    }
    report_shortfalls(job, drawn, sites);
    const std::string type = job.layer->paint_type.empty() ? job.layer->name : job.layer->paint_type;
    for (const db::Rect& r : sites.placed_cells()) {
      result_.plan.shapes.push_back(FillShape{job.layer->name, r, type});
    }
    if (is_base(*job.layer)) {
      bases_.emplace(job.layer->name, std::move(sites));
    }
    return diag::Done{};
  }

  [[nodiscard]] bool is_base(const FillLayer& layer) const {
    return std::any_of(recipe_.layers.begin(), recipe_.layers.end(),
                       [&](const FillLayer& l) { return l.on == layer.name; });
  }

  diag::Status fill_windows(const LayerJob& job, const AreaGrid& drawn, SiteGrid& sites) {
    for (const db::Coord y : ys_) {
      for (const db::Coord x : xs_) {
        if (cancelled(request_.controls)) {
          return cancelled_error();
        }
        const db::Rect window = window_at(x, y);
        (void)place_window(sites, window, *job.layer->target, drawn_area(drawn, window));
        if (request_.controls.progress) {
          request_.controls.progress(++done_, result_.stats.windows);
        }
        if (diag::Status ok = check_fill_shapes(result_.plan.shapes.size() + sites.placed_count(),
                                                request_.controls.limits);
            !ok.ok()) {
          return ok;
        }
      }
    }
    return diag::Done{};
  }

  // Measured once every window is topped up: a later window may have added
  // cells to an earlier one it overlaps.
  void report_shortfalls(const LayerJob& job, const AreaGrid& drawn, const SiteGrid& sites) {
    std::size_t count = 0;
    for (const db::Coord y : ys_) {
      for (const db::Coord x : xs_) {
        const db::Rect window = window_at(x, y);
        const std::int64_t area = drawn_area(drawn, window) + sites.placed_area(window);
        if (area >= area_of(window, job.minimum)) {
          continue;
        }
        const double total = static_cast<double>(window.width()) * static_cast<double>(window.height());
        result_.shortfalls.push_back(
            WindowShortfall{job.layer->name, window, static_cast<double>(area) / total, job.minimum});
        if (++count <= kMaxShortfallNotes) {
          result_.notes.push_back(shortfall_note(result_.shortfalls.back()));
        }
      }
    }
    if (count > kMaxShortfallNotes) {
      result_.notes.push_back(diag::make(codes::kWindowBelowMinimum,
                                         "Fill layer " + job.layer->name + ": " + std::to_string(count) +
                                             " windows stay below the minimum; the first " +
                                             std::to_string(kMaxShortfallNotes) + " are listed."));
    }
  }

  [[nodiscard]] diag::Diagnostic shortfall_note(const WindowShortfall& s) const {
    const double um = layers_.units().nm_per_internal() / 1000.0;
    char text[160];
    std::snprintf(text, sizeof text, ": the window (%.3f, %.3f) (%.3f, %.3f) um reaches %.3f, below %.3f.",
                  s.window.x0 * um, s.window.y0 * um, s.window.x1 * um, s.window.y1 * um, s.value, s.minimum);
    return diag::make(codes::kWindowBelowMinimum, "Fill layer " + s.layer + text);
  }

  const FillRequest& request_;
  const Recipe& recipe_;
  const db::CellDef& drawn_;
  const Obstructions& obstructions_;
  detail::StyleLayers layers_;
  mask::LayerPlanes planes_;            // after layers_, whose pool it uses
  db::Rect region_{0, 0, 0, 0};
  db::Rect area_{0, 0, 0, 0};           // the region and the widest spacing around it
  db::Coord window_ = 1;
  std::vector<db::Coord> xs_;
  std::vector<db::Coord> ys_;
  std::vector<LayerJob> jobs_;
  std::map<std::string, SiteGrid, std::less<>> bases_;  // the layers others are placed on
  std::uint64_t done_ = 0;
  FillResult result_;
};

}  // namespace

diag::Outcome<FillResult> generate_native(const FillRequest& request) {
  if (request.session == nullptr || request.top == nullptr || request.recipe == nullptr) {
    return diag::make(codes::kNoRecipe, "native fill: no session, top cell or recipe.");
  }
  std::shared_ptr<const mask::OutputStyle> style = request.session->mask.output_styles.current_shared();
  if (style == nullptr) {
    return diag::make(kNoStyle, "No CIF output style set!");
  }
  diag::Outcome<Obstructions> obstructions = collect_obstructions(request);
  if (!obstructions.ok()) {
    return obstructions.error();
  }
  diag::Outcome<DrawnLayout> drawn =
      drawn_layout(*request.session->technology, *request.top, request.host.magic_compat);
  if (!drawn.ok()) {
    return drawn.error();
  }
  return NativeFill(request, drawn.value(), obstructions.value(), std::move(style)).run();
}

}  // namespace hefesto::tapeout::fill

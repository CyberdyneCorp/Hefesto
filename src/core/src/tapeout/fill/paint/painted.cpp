// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The magic-paint-style flow (design D7; tasks.md 5.4): the recipe's output
// style (gf180mcu `metfill`) is evaluated flat over the top cell's extent
// (FIXED_BBOX, else its bounding box) in a copy of the session's style set,
// and each enabled fill layer becomes the shapes `cif paint LAYER TYPE CELL`
// paints: every generated tile divided by the style's scale factor
// (truncating, as cifPaintDBFunc does), degenerate results skipped. The
// plan is painted by apply() into `<top>_fill`. Fill layers default to the
// metal layers; `difffill` and `polyfill` only when the recipe's `layers`
// option names them, with TAPEOUT-FILLGEN-010 (Q-TAPEOUT-6). A layer the
// style lacks (a metal stack's defines) is skipped. Shapes that overlap an
// obstruction of every layer (a "no fill over" use, the seal ring, a
// reserved region) are left out whole.
//
// Owner: GFFILL.

#include "hefesto/tapeout/fill/paint/painted.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/gen/generate.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/coverage.hpp"
#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"

namespace hefesto::tapeout::fill {

namespace {

bool overlaps(const db::Rect& a, const db::Rect& b) {
  return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}

bool requested(const Recipe& recipe, const FillLayer& layer) {
  const auto& names = recipe.options.layers;
  return std::find(names.begin(), names.end(), layer.name) != names.end();
}

// The recipe's layers this run paints, in recipe order.
std::vector<const FillLayer*> enabled_layers(const Recipe& recipe, std::vector<diag::Diagnostic>& notes) {
  std::vector<const FillLayer*> out;
  std::string extra;
  for (const FillLayer& layer : recipe.layers) {
    if (layer.on_request && !requested(recipe, layer)) {
      continue;
    }
    if (layer.on_request) {
      extra += (extra.empty() ? "" : ", ") + layer.name;
    }
    out.push_back(&layer);
  }
  if (!extra.empty()) {
    notes.push_back(diag::make(codes::kGfDiffPolyFill,
                               "Fill layers " + extra + " are enabled: their obstructions follow the reference "
                                                        "style, and DRC flags the fill they leave (Q-TAPEOUT-6)."));
  }
  return out;
}

// The top's FIXED_BBOX, else the drawn layout's bounding box (the fill
// cell left out).
db::Rect extent_of(const db::CellDef& top, const db::CellDef& drawn) {
  const db::PropertyValue* value = top.properties().find("FIXED_BBOX");
  if (value != nullptr) {
    if (const auto* dims = std::get_if<db::DimensionList>(value); dims != nullptr && dims->values.size() >= 4) {
      const auto& v = dims->values;
      return db::Rect{v[0], v[1], v[2], v[3]};
    }
  }
  return drawn.bbox();
}

class PaintRun {
 public:
  PaintRun(const FillRequest& request, const db::CellDef& drawn, const mask::OutputStyle& style,
           const Obstructions& obstructions)
      : request_(request), drawn_(drawn), style_(style), obstructions_(obstructions),
        source_(coverage_source(*request.session, request.host.magic_compat)),
        scale_(std::max(style.scale.scale_factor, 1)) {}

  // The shapes of one layer; a layer the style lacks gives none.
  diag::Status add_layer(const FillLayer& layer, const db::Rect& area, std::vector<FillShape>& out) {
    if (!mask::select_layers(style_, layer.name).ok()) {
      return diag::Done{};
    }
    diag::Outcome<std::vector<db::TileView>> tiles =
        mask::see_tiles(source_, style_, drawn_, layer.name, area, ctx_);
    if (!tiles.ok()) {
      return tiles.error();
    }
    for (const db::TileView& t : tiles.value()) {
      const db::Rect r{t.area.x0 / scale_, t.area.y0 / scale_, t.area.x1 / scale_, t.area.y1 / scale_};
      if (r.x0 == r.x1 || r.y0 == r.y1 || blocked(r)) {
        continue;
      }
      out.push_back(FillShape{layer.name, r, layer.paint_type});
    }
    return check_fill_shapes(out.size(), request_.controls.limits);
  }

 private:
  [[nodiscard]] bool blocked(const db::Rect& r) const {
    return std::any_of(obstructions_.all_layers.begin(), obstructions_.all_layers.end(),
                       [&](const db::Rect& o) { return overlaps(r, o); });
  }

  const FillRequest& request_;
  const db::CellDef& drawn_;
  const mask::OutputStyle& style_;
  const Obstructions& obstructions_;
  mask::GenerationSource source_;
  mask::GenerationContext ctx_;
  db::Coord scale_;
};

bool cancelled(const RunControls& controls) {
  return controls.cancel != nullptr && controls.cancel->load(std::memory_order_relaxed);
}

}  // namespace

diag::Outcome<FillResult> generate_painted(const FillRequest& request) {
  if (request.session == nullptr || request.top == nullptr || request.recipe == nullptr) {
    return diag::make(codes::kNoRecipe, "metfill: no session, top cell or recipe.");
  }
  diag::Outcome<std::shared_ptr<const mask::OutputStyle>> style =
      density_style(*request.session, request.recipe->style, request.host.magic_compat);
  if (!style.ok()) {
    return style.error();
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
  FillResult result;
  const std::vector<const FillLayer*> layers = enabled_layers(*request.recipe, result.notes);
  PaintRun run(request, *drawn.value().top, *style.value(), obstructions.value());
  const db::Rect area = extent_of(*request.top, *drawn.value().top);
  std::uint64_t done = 0;
  for (const FillLayer* layer : layers) {
    if (cancelled(request.controls)) {
      return diag::make(codes::kFillCancelled, "Fill generation was cancelled; the previous fill is unchanged.");
    }
    if (diag::Status ok = run.add_layer(*layer, area, result.plan.shapes); !ok.ok()) {
      return ok.error();
    }
    if (request.controls.progress) {
      request.controls.progress(++done, layers.size());
    }
  }
  result.plan.cell_name = request.top->name() + "_fill";
  result.plan.recipe_id = request.recipe->id;
  result.stats.shapes = result.plan.shapes.size();
  return result;
}

}  // namespace hefesto::tapeout::fill

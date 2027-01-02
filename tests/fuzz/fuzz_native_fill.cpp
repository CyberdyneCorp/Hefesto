// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the native lattice fill (capability
// tapeout-fill-and-density "Native fill for KLayout-only PDKs", "Fill
// blockage and protected regions"; openspec/changes/m13-tapeout-fill design
// D8, D17, tasks.md 8.2). The bytes choose a two-layer native recipe within
// the caps (cell, pitch, spacings, target, window, step, keepout mode, the
// base layer) and a small layout of drawn, keepout and blockage rectangles.
// Checks: no crash, the same result twice, every fill cell on the lattice
// size, inside the boundary, clear of the drawn metal by the spacing and of
// the blockage, no two cells closer than the recipe's space, and a window
// reported below its minimum only when it is.
//
// Owner: NATIVE.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/native/native.hpp"
#include "hefesto/tech/technology.hpp"

namespace {

namespace fill = hefesto::tapeout::fill;
namespace db = hefesto::db;
namespace mask = hefesto::mask;
namespace tech = hefesto::tech;

constexpr int kTypes = 7;
constexpr const char* kNames[kTypes] = {"edge", "m1", "m1fill", "m2", "m2fill", "well", "block"};
constexpr fill::GdsPair kGds[kTypes] = {{189, 0}, {8, 0}, {8, 22}, {10, 0}, {10, 22}, {31, 0}, {160, 0}};
constexpr fill::Nm kNmPerUnit = 10;

void require(bool condition) {
  if (!condition) {
    std::abort();
  }
}

class Bytes {
 public:
  Bytes(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
  [[nodiscard]] bool empty() const { return at_ >= size_; }
  /// A value in [low, high]; `low` once the input is used up.
  int pick(int low, int high) {
    const int b = empty() ? 0 : data_[at_++];
    return low + b % (high - low + 1);
  }

 private:
  const std::uint8_t* data_;
  std::size_t size_;
  std::size_t at_ = 0;
};

std::shared_ptr<const tech::Technology> make_technology() {
  tech::TechnologyBuilder b;
  b.set_name("fuzz");
  for (const char* name : kNames) {
    require(b.add_plane(std::string{"p_"} + name).ok());
  }
  for (const char* name : kNames) {
    require(b.add_type(std::string{"p_"} + name, name).ok());
  }
  return b.finalize().value();
}

std::shared_ptr<const mask::OutputStyle> make_style(const tech::Technology& t) {
  auto style = std::make_shared<mask::OutputStyle>();
  style->name = "gdsii";
  style->scale.scale_factor = 1;
  for (int i = 0; i < kTypes; ++i) {
    mask::LayerOp op;
    op.kind = mask::OpKind::op_or;
    op.types.set(*t.find_type(kNames[i]).id);
    mask::OutputLayer layer;
    layer.name = kNames[i];
    layer.ops = {op};
    layer.gds = mask::GdsLayer{kGds[i].layer, kGds[i].datatype};
    style->layers.push_back(std::move(layer));
  }
  style->radius = style->compute_halo();
  return style;
}

fill::FillLayer make_layer(Bytes& in, int drawn, fill::Nm pitch) {
  fill::FillLayer layer;
  layer.name = kNames[drawn];
  layer.paint_type = kNames[drawn + 1];
  layer.drawn = kGds[drawn];
  layer.gds = kGds[drawn + 1];
  layer.target = in.pick(0, 100) / 100.0;
  fill::Lattice lattice;
  lattice.pitch = pitch;
  lattice.cell = std::min<fill::Nm>(pitch, in.pick(100, 400) * kNmPerUnit);
  lattice.drawn_spacing = in.pick(0, 200) * kNmPerUnit;
  layer.lattice = lattice;
  const auto mode = in.pick(0, 1) == 0 ? fill::KeepoutMode::area : fill::KeepoutMode::edge;
  layer.keepouts = {fill::Keepout{kGds[5], in.pick(0, 200) * kNmPerUnit, mode, "fuzz"}};
  return layer;
}

fill::Recipe make_recipe(Bytes& in) {
  fill::Recipe recipe;
  recipe.id = "fuzz";
  recipe.kind = fill::RecipeKind::native;
  recipe.window = in.pick(10, 60) * 1'000;
  recipe.step = std::min<fill::Nm>(recipe.window, in.pick(5, 60) * 1'000);
  const fill::Nm pitch = in.pick(101, 355) * 2 * kNmPerUnit;
  recipe.layers.push_back(make_layer(in, 1, pitch));
  recipe.layers.push_back(make_layer(in, 3, pitch));
  if (in.pick(0, 1) == 1) {
    recipe.layers[1].on = recipe.layers[0].name;
  }
  recipe.blockages = {"160/0"};
  return recipe;
}

struct Painted {
  int type = 0;
  db::Rect rect;
};

std::vector<Painted> paint_layout(Bytes& in, db::CellDef& top, const tech::Technology& t) {
  std::vector<Painted> out{{0, db::Rect{0, 0, in.pick(10, 120) * 100, in.pick(10, 120) * 100}}};
  constexpr int kDrawn[] = {1, 3, 5, 6};
  while (!in.empty() && out.size() < 24) {
    const int type = kDrawn[in.pick(0, 3)];
    const db::Coord x = in.pick(0, 255) * 48 - 200;
    const db::Coord y = in.pick(0, 255) * 48 - 200;
    out.push_back({type, db::Rect{x, y, x + in.pick(1, 200) * 7, y + in.pick(1, 200) * 7}});
  }
  for (const Painted& p : out) {
    require(db::paint_type(top, t, p.rect, *t.find_type(kNames[p.type]).id).ok());
  }
  db::recompute_bbox(top);
  return out;
}

bool closer(const db::Rect& a, const db::Rect& b, std::int64_t spacing) {
  return a.x0 < b.x1 + spacing && b.x0 < a.x1 + spacing && a.y0 < b.y1 + spacing && b.y0 < a.y1 + spacing;
}

void check_shapes(const fill::FillResult& result, const fill::Recipe& recipe, const std::vector<Painted>& layout) {
  const db::Rect& edge = layout.front().rect;
  const fill::FillShape* previous = nullptr;
  for (const fill::FillShape& s : result.plan.shapes) {
    const bool first = s.layer == recipe.layers[0].name;
    const fill::Lattice& lattice = *recipe.layers[first ? 0 : 1].lattice;
    require(s.rect.width() * kNmPerUnit == lattice.cell && s.rect.height() * kNmPerUnit == lattice.cell);
    require(s.rect.x0 >= edge.x0 && s.rect.y0 >= edge.y0 && s.rect.x1 <= edge.x1 && s.rect.y1 <= edge.y1);
    for (const Painted& p : layout) {
      const bool own = p.type == (first ? 1 : 3);
      require(!(own && closer(s.rect, p.rect, lattice.drawn_spacing / kNmPerUnit)));
      require(!(p.type == 6 && closer(s.rect, p.rect, 0)));
    }
    if (previous != nullptr && previous->layer == s.layer) {
      require(!closer(s.rect, previous->rect, (lattice.pitch - lattice.cell) / kNmPerUnit));
    }
    previous = &s;
  }
  for (const fill::WindowShortfall& w : result.shortfalls) {
    require(w.value <= w.minimum);
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  static const std::shared_ptr<const tech::Technology> technology = make_technology();
  static const std::shared_ptr<const mask::OutputStyle> style = make_style(*technology);
  Bytes in{data, size};
  hefesto::editor::EditorState editor;
  editor.technology = technology;
  editor.mask.output_styles.styles = {style};
  editor.mask.output_styles.base = {style};
  editor.mask.output_styles.current = 0;
  db::CellDef& top = *editor.cells.create("top", technology->plane_count()).value();
  top.flags().available = true;
  const fill::Recipe recipe = make_recipe(in);
  const std::vector<Painted> layout = paint_layout(in, top, *technology);
  fill::RuleSet rules;
  rules.boundary = {fill::BoundaryLayer{"edge", kGds[0]}};
  fill::FillRequest request;
  request.session = &editor;
  request.top = &top;
  request.recipe = &recipe;
  request.rules = &rules;
  const auto first = fill::generate(request);
  const auto second = fill::generate(request);
  require(first.ok() == second.ok());
  if (first.ok()) {
    require(first.value().plan.shapes == second.value().plan.shapes);
    check_shapes(first.value(), recipe, layout);
  }
  return 0;
}

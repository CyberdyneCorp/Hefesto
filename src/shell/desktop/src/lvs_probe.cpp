// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probe highlights of the LVS result browser (see lvs_probe.hpp).
//
// Owner: SHELL (M9 R9, task 17.2).

#include "hefesto/shell/lvs_probe.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <tuple>
#include <utility>

#include "hefesto/connect/search.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/schem/file/document.hpp"
#include "hefesto/schem/file/properties.hpp"
#include "hefesto/shell/drc_models.hpp"

namespace hefesto::shell {

namespace {

using Kind = lvs::ObjectRef::Kind;

std::string_view kind_word(Kind kind) noexcept {
  switch (kind) {
    case Kind::device:
      return "device";
    case Kind::pin:
      return "pin";
    case Kind::net:
      break;
  }
  return "net";
}

/// `x1[2,0]` -> {2, 0}; `x1[3]` -> {3}; `x1` -> {}.
std::vector<std::int32_t> subscripts(std::string_view id) {
  std::vector<std::int32_t> out;
  const std::size_t open = id.rfind('[');
  if (open == std::string_view::npos || id.back() != ']') return out;
  std::string_view inside = id.substr(open + 1, id.size() - open - 2);
  while (!inside.empty()) {
    std::int32_t v = 0;
    const auto [end, ec] = std::from_chars(inside.data(), inside.data() + inside.size(), v);
    if (ec != std::errc{}) return {};
    out.push_back(v);
    inside.remove_prefix(static_cast<std::size_t>(end - inside.data()));
    if (!inside.empty() && inside.front() == ',') inside.remove_prefix(1);
  }
  return out;
}

db::Transform element_of(const db::CellUse& use, std::string_view id) {
  if (!use.array.is_array()) return use.transform;
  const std::vector<std::int32_t> at = subscripts(id);
  std::int32_t x = use.array.xlo;
  std::int32_t y = use.array.ylo;
  if (at.size() == 2) {
    x = at[0];
    y = at[1];
  } else if (at.size() == 1) {
    (use.array.xlo != use.array.xhi ? x : y) = at[0];
  }
  return db::element_transform(use, x, y);
}

tech::TypeMask start_types(const tech::Technology& tech, std::string_view type) {
  if (!type.empty()) {
    if (const auto found = tech.find_type(type); found.ok()) return tech::TypeMask::of(*found.id);
  }
  tech::TypeMask all = tech::TypeMask::all();
  all.set(tech::kSpace, false);
  return all;
}

class AreaCollector final : public connect::NetVisitor {
 public:
  explicit AreaCollector(LvsProbeAreas& out) : out_(out) {}
  bool on_tile(const connect::NetTile& tile) override {
    if (out_.areas.size() >= kMaxProbeAreas) {
      out_.truncated = true;
      return false;
    }
    out_.areas.push_back(tile.tile.area);
    ++found_;
    return true;
  }
  [[nodiscard]] std::size_t found() const noexcept { return found_; }

 private:
  LvsProbeAreas& out_;
  std::size_t found_ = 0;
};

/// The root point of `place`, when it starts at `root` and its uses exist;
/// a top-pair place (empty `cell`) starts at the run's `top` cell.
std::optional<db::Point> root_point(const db::CellDef& root, std::string_view top, const lvs::LayoutRef& place) {
  const std::string_view cell = place.cell.empty() ? top : std::string_view{place.cell};
  if (!cell.empty() && cell != root.name()) return std::nullopt;
  const std::optional<db::Transform> to_root = use_path_transform(root, place.use_path);
  if (!to_root) return std::nullopt;
  return db::apply(*to_root, place.point);
}

db::Rect united(const db::Rect& a, const db::Rect& b) {
  return db::Rect{std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
}

std::optional<db::Rect> united(const std::optional<db::Rect>& a, const std::optional<db::Rect>& b) {
  if (!a) return b;
  if (!b) return a;
  return united(*a, *b);
}

}  // namespace

std::string lvs_probe_command(lvs::ObjectRef::Kind kind, int circuit, std::string_view name, std::string_view cell) {
  std::string line = "lvs probe " + std::string{kind_word(kind)} + " " + std::to_string(circuit) + " " +
                     command_word(name);
  if (!cell.empty()) line += " " + command_word(cell);
  return line;
}

std::string lvs_zoom_command(const db::Rect& area) {
  const auto word = [](db::Coord v) { return std::to_string(v) + "i"; };
  return "box values " + word(area.x0) + " " + word(area.y0) + " " + word(area.x1) + " " + word(area.y1) + "; " +
         std::string(kDrcZoomCommand);
}

std::optional<db::Transform> use_path_transform(const db::CellDef& root, const std::vector<std::string>& use_path) {
  db::Transform to_root = db::kIdentity;
  const db::CellDef* def = &root;
  for (const std::string& id : use_path) {
    const db::CellUse* use = db::find_use(*def, id);
    if (use == nullptr || use->def == nullptr) return std::nullopt;
    to_root = db::compose(to_root, element_of(*use, id));
    def = use->def;
  }
  return to_root;
}

LvsProbeAreas lvs_probe_areas(const db::CellDef& root, const tech::Technology& tech, lvs::ObjectRef::Kind kind,
                              const std::vector<lvs::LayoutRef>& places, bool magic_compat, std::string_view top) {
  LvsProbeAreas out;
  connect::SearchOptions options;
  options.magic_compat = magic_compat;
  if (kind == Kind::device) {  // the device's own region: its type connects to itself only
    options.connect = [](tech::TileType type) { return tech::TypeMask::of(type); };
  }
  for (const lvs::LayoutRef& place : places) {
    const std::optional<db::Point> p = out.truncated ? std::nullopt : root_point(root, top, place);
    if (!p) {
      ++out.unresolved;
      continue;
    }
    connect::SearchStart start;
    start.area = db::Rect{p->x, p->y, p->x + 1, p->y + 1};
    start.types = start_types(tech, place.type);
    AreaCollector collect{out};
    const diag::Status status = connect::search_hierarchical(root, tech, start, options, collect);
    if (!status.ok() || collect.found() == 0) ++out.unresolved;
  }
  // The search may report a tile more than once (two places on one net, a
  // tile met again from another plane): each area is drawn once.
  std::sort(out.areas.begin(), out.areas.end(), [](const db::Rect& a, const db::Rect& b) {
    return std::tie(a.x0, a.y0, a.x1, a.y1) < std::tie(b.x0, b.y0, b.x1, b.y1);
  });
  out.areas.erase(std::unique(out.areas.begin(), out.areas.end()), out.areas.end());
  return out;
}

std::optional<db::Rect> bounding_box(const std::vector<db::Rect>& areas) {
  std::optional<db::Rect> box;
  for (const db::Rect& r : areas) box = box ? united(*box, r) : r;
  return box;
}

// --- LvsLayoutHighlight --------------------------------------------------------------------

LvsLayoutHighlight::LvsLayoutHighlight() : state_(std::make_shared<State>()) {}

std::optional<db::Rect> LvsLayoutHighlight::set(const db::CellDef* root, std::vector<db::Rect> areas) {
  const std::optional<db::Rect> before = root == state_->root ? bbox() : std::nullopt;
  state_->root = root;
  state_->areas = std::move(areas);
  return united(before, bbox());
}

std::optional<db::Rect> LvsLayoutHighlight::clear() {
  const std::optional<db::Rect> before = bbox();
  state_->areas.clear();
  return before;
}

const db::CellDef* LvsLayoutHighlight::root() const noexcept {
  return state_->root;
}

const std::vector<db::Rect>& LvsLayoutHighlight::areas() const noexcept {
  return state_->areas;
}

std::optional<db::Rect> LvsLayoutHighlight::bbox() const {
  return bounding_box(state_->areas);
}

view::HighlightClient LvsLayoutHighlight::client() const {
  return [state = state_](const view::HighlightContext& ctx, display::HighlightScene& out) {
    if (state->root == nullptr || ctx.window.root() != state->root) return;
    for (const db::Rect& r : state->areas) {
      if (!db::touch(r, ctx.area)) continue;
      display::HighlightItem item;
      item.shape = display::HighlightShape::outline;
      item.style = display::kStyleOutlineHighlights;
      item.rect = r;
      out.items.push_back(std::move(item));
    }
  };
}

bool LvsLayoutHighlight::install(view::HighlightLayer& layer) const {
  return layer.add_client(std::string{kLvsProbeClient}, client());
}

std::vector<std::string> schematic_probe_lines(const netlist::SchematicRef& ref, const schem::Document& document) {
  const std::size_t index = ref.object.index;
  if (ref.object.kind == schem::ObjectKind::wire && index < document.wires.size()) {
    return {"schematic hilight clear", "schematic hilight wire " + std::to_string(index)};
  }
  if (ref.object.kind == schem::ObjectKind::instance && index < document.instances.size()) {
    const auto name = schem::get_token(document.instances[index].props, "name");
    if (name && !name->empty()) return {"schematic hilight clear", "schematic hilight instance " + command_word(*name)};
  }
  return {};
}

bool same_schematic(const netlist::SchematicRef& ref, const platform::Path& document_path) {
  return !document_path.empty() && platform::Path{ref.schematic}.lexically_normal() == document_path.lexically_normal();
}

std::optional<std::string> schematic_open_line(const netlist::SchematicRef& ref, const platform::Path& active_path) {
  if (ref.schematic.empty() || same_schematic(ref, active_path)) return std::nullopt;
  return "schematic open " + command_word(ref.schematic);
}

}  // namespace hefesto::shell

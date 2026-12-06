// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Read-only snapshots and the batched paint query (see snapshot.hpp).
// Owner: IO (openspec/changes/m13-plugins design D3, D16).

#include "hefesto/plugin/snapshot/snapshot.hpp"

#include <algorithm>
#include <map>
#include <type_traits>
#include <variant>

#include "hefesto/db/lock.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/select/selection.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::plugin::snapshot {

namespace {

constexpr db::Rect kEverywhere{-db::kInfinity, -db::kInfinity, db::kInfinity, db::kInfinity};

std::vector<Layer> copy_layers(const tech::Technology& technology) {
  std::vector<Layer> layers;
  for (std::size_t t = 1; t < technology.type_count(); ++t) {  // 0 is space
    const auto type = static_cast<tech::TileType>(t);
    Layer layer;
    layer.type = static_cast<std::uint32_t>(t);
    layer.name = std::string{technology.type_name(type)};
    if (const auto plane = technology.home_plane(type)) {
      layer.plane = std::string{technology.plane_name(*plane)};
    }
    layer.contact = technology.is_contact(type);
    layer.names = technology.type_names(type, true);
    layers.push_back(std::move(layer));
  }
  return layers;
}

// Every tile of `def` per type, from the type's home plane only.
std::vector<std::vector<db::Rect>> copy_paint(const db::CellDef& def, const tech::Technology& technology) {
  std::vector<std::vector<db::Rect>> paint(technology.type_count());
  tech::TypeMask types = tech::TypeMask::all();
  types.clear_type(tech::kSpace);
  for (std::size_t p = 0; p < def.plane_count(); ++p) {
    const auto plane = static_cast<tech::PlaneId>(p);
    def.plane(plane).enumerate(kEverywhere, types, [&](const db::TileView& tile) {
      const std::size_t t = tile.type;
      if (t < paint.size() && technology.home_plane(tile.type) == plane) {
        paint[t].push_back(tile.area);
      }
      return true;
    });
  }
  return paint;
}

class Copier {
 public:
  Copier(Data& data, const tech::Technology& technology) : data_(data), technology_(technology) {}

  // The index of `def`'s snapshot cell, copying it (and its children)
  // the first time.
  std::uint32_t add(const db::CellDef& def, std::string name) {
    if (const auto it = index_.find(&def); it != index_.end()) {
      return it->second;
    }
    const auto index = static_cast<std::uint32_t>(data_.cells.size());
    index_.emplace(&def, index);
    data_.cells.emplace_back();
    {
      Cell& cell = data_.cells.back();
      cell.name = std::move(name);
      cell.bbox = def.bbox();
      cell.paint = copy_paint(def, technology_);
      cell.labels = def.labels();
      cell.properties = def.properties();
    }
    std::vector<Child> children;
    for (const auto& use : def.uses()) {
      if (use == nullptr || use->def == nullptr) {
        continue;
      }
      const std::uint32_t child = add(*use->def, use->def->name());
      children.push_back(Child{use->id, child, use->transform, use->array});
    }
    data_.cells[index].children = std::move(children);  // `cells` may have grown
    return index;
  }

 private:
  Data& data_;
  const tech::Technology& technology_;
  std::map<const db::CellDef*, std::uint32_t> index_;
};

struct PropertyText {
  std::string operator()(const std::string& v) const { return v; }
  std::string operator()(const db::IntegerList& v) const { return join(v.values); }
  std::string operator()(const db::DimensionList& v) const { return join(v.values); }
  std::string operator()(const db::DoubleList& v) const { return join(v.values); }
  std::string operator()(const db::PlaneValue& v) const {
    std::string out;
    for (const db::Rect& r : db::plane_property_tiles(v)) {
      for (const db::Coord c : {r.x0, r.y0, r.x1, r.y1}) {
        out += (out.empty() ? "" : " ") + std::to_string(c);
      }
    }
    return out;
  }

  template <typename T>
  static std::string join(const std::vector<T>& values) {
    std::string out;
    for (const T v : values) {
      out += (out.empty() ? "" : " ") + std::to_string(v);
    }
    return out;
  }
};

}  // namespace

std::optional<std::uint32_t> Snapshot::find_cell(std::string_view name) const {
  if (data_ == nullptr) {
    return std::nullopt;
  }
  for (std::size_t i = 0; i < data_->cells.size(); ++i) {
    if (data_->cells[i].name == name) {
      return static_cast<std::uint32_t>(i);
    }
  }
  return std::nullopt;
}

const Cell* Snapshot::cell(std::uint32_t index) const {
  if (data_ == nullptr || index >= data_->cells.size()) {
    return nullptr;
  }
  return &data_->cells[index];
}

const Layer* Snapshot::find_layer(std::string_view name) const {
  if (data_ == nullptr) {
    return nullptr;
  }
  for (const Layer& layer : data_->layers) {
    if (layer.name == name || std::find(layer.names.begin(), layer.names.end(), name) != layer.names.end()) {
      return &layer;
    }
  }
  return nullptr;
}

Snapshot take(editor::EditorState& editor, const db::CellDef* root) {
  auto data = std::make_shared<Data>();
  const db::DatabaseLock::Shared guard(editor.database_lock);
  const tech::Technology& technology = *editor.technology;
  data->layers = copy_layers(technology);
  Copier copier{*data, technology};
  if (root != nullptr) {
    data->root = copier.add(*root, root->name());
  }
  if (const db::CellDef* selected = editor.selection.def(); selected != nullptr && !editor.selection.empty()) {
    data->selection = copier.add(*selected, std::string{kSelectionCell});
  }
  data->box = editor.box;
  const db::CellDef* box_root = editor.box_root != nullptr ? editor.box_root : editor.edit_cell;
  data->box_cell = box_root != nullptr ? box_root->name() : std::string{};
  data->edit_cell = editor.edit_cell != nullptr ? editor.edit_cell->name() : std::string{};
  return Snapshot{std::move(data)};
}

std::string property_text(const db::PropertyValue& value) {
  return std::visit(PropertyText{}, value);
}

std::optional<PaintIter> begin(const Snapshot& snapshot, std::uint32_t cell, std::uint32_t layer,
                               std::optional<db::Rect> clip) {
  const Cell* c = snapshot.cell(cell);
  if (c == nullptr || layer >= c->paint.size()) {
    return std::nullopt;
  }
  return PaintIter{snapshot.shared(), c->paint[layer], clip};
}

}  // namespace hefesto::plugin::snapshot

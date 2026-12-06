// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Read-only snapshots of the layout for plugins and the batched paint query
// (capability plugin-api, requirements "Layout access", "Snapshot paint
// enumeration"; Q-PLUGIN-28, design D16).
//
// take() copies a cell and its hierarchy while it holds the database lock
// shared (the concurrent-reader mechanism of background DRC, db/lock.hpp),
// so the snapshot is immutable and stays valid, reference-counted, while
// the command thread keeps editing. The copy keeps each layer type's tiles
// as rectangles in the plane's canonical enumeration order (only from the
// type's home plane, so a contact is listed once), which makes the paint
// query a copy of ready rectangles: an unclipped batch is a straight copy,
// a clipped one filters and clips on the way.
//
// Every query is `any-thread`: a snapshot never touches the live database
// after take() returns.
//
// Owner: IO (openspec/changes/m13-plugins design D3, D16).

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/db/transform.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::plugin::snapshot {

/// One layer type of the technology.
struct Layer {
  std::uint32_t type = 0;  // the tile type number
  std::string name;        // long name
  std::string plane;       // home plane's long name
  bool contact = false;
  std::vector<std::string> names;  // every name of the type (aliases included)
};

/// One child use of a snapshot cell.
struct Child {
  std::string id;           // instance id
  std::uint32_t cell = 0;   // index of the child's snapshot cell
  db::Transform transform;  // child -> parent
  db::ArrayInfo array;
};

/// One cell of a snapshot.
struct Cell {
  std::string name;
  db::Rect bbox;
  /// Tiles per layer type (index = type number), in canonical order.
  std::vector<std::vector<db::Rect>> paint;
  std::vector<db::Label> labels;
  db::PropertyStore properties;
  std::vector<Child> children;
};

/// The name of the selection's snapshot cell.
inline constexpr std::string_view kSelectionCell = "(selection)";

struct Data {
  std::vector<Layer> layers;
  std::vector<Cell> cells;  // cells[0] is the snapshot's root when there is one
  std::optional<std::uint32_t> root;
  std::optional<std::uint32_t> selection;  // the "(selection)" cell
  std::optional<db::Rect> box;             // in the box cell's coordinates
  std::string box_cell;
  std::string edit_cell;
};

class Snapshot {
 public:
  Snapshot() = default;
  explicit Snapshot(std::shared_ptr<const Data> data) : data_(std::move(data)) {}

  [[nodiscard]] bool valid() const noexcept { return data_ != nullptr; }
  [[nodiscard]] const Data& data() const noexcept { return *data_; }
  [[nodiscard]] const std::shared_ptr<const Data>& shared() const noexcept { return data_; }

  [[nodiscard]] std::optional<std::uint32_t> find_cell(std::string_view name) const;
  [[nodiscard]] const Cell* cell(std::uint32_t index) const;
  /// The layer named `name` (long name, or any name the technology had for
  /// it when the snapshot was taken).
  [[nodiscard]] const Layer* find_layer(std::string_view name) const;

 private:
  std::shared_ptr<const Data> data_;
};

/// Copies `root` and its hierarchy, the technology's layer types, the
/// selection, the box and the edit cell. `root` may be nullptr (no cell).
/// Takes the database lock shared; on the command thread inside a command
/// it is admitted at once (re-entrant).
[[nodiscard]] Snapshot take(editor::EditorState& editor, const db::CellDef* root);

/// The property's value as plugin text: a string as is, a list of numbers
/// space-separated (DoubleList entries as stored), a plane value as its
/// rectangles' coordinates.
[[nodiscard]] std::string property_text(const db::PropertyValue& value);

/// A pull iterator over one layer's tiles of one snapshot cell, clipped to
/// an optional area ("Snapshot paint enumeration"). It holds the snapshot's
/// data, so it is valid as long as it lives.
class PaintIter {
 public:
  PaintIter() = default;
  PaintIter(std::shared_ptr<const Data> pin, const std::vector<db::Rect>& tiles, std::optional<db::Rect> clip)
      : pin_(std::move(pin)), tiles_(&tiles), clip_(clip) {}

  /// Fills up to `cap` rectangles through `store(i, rect)`; the count (0
  /// once every tile has been returned).
  template <typename Store>
  std::uint32_t next(std::uint32_t cap, Store&& store) {
    if (tiles_ == nullptr) {
      return 0;
    }
    const std::vector<db::Rect>& tiles = *tiles_;
    std::uint32_t n = 0;
    if (!clip_) {
      for (; n < cap && position_ < tiles.size(); ++n, ++position_) {
        store(n, tiles[position_]);
      }
      return n;
    }
    for (; n < cap && position_ < tiles.size(); ++position_) {
      const db::Rect& t = tiles[position_];
      const db::Rect c{std::max(t.x0, clip_->x0), std::max(t.y0, clip_->y0), std::min(t.x1, clip_->x1),
                       std::min(t.y1, clip_->y1)};
      if (!c.is_null()) {
        store(n++, c);
      }
    }
    return n;
  }

 private:
  std::shared_ptr<const Data> pin_;
  const std::vector<db::Rect>* tiles_ = nullptr;
  std::optional<db::Rect> clip_;
  std::size_t position_ = 0;
};

/// The iterator over `layer` (a tile type number) of snapshot cell `cell`;
/// nullopt for an unknown cell or layer.
[[nodiscard]] std::optional<PaintIter> begin(const Snapshot& snapshot, std::uint32_t cell, std::uint32_t layer,
                                             std::optional<db::Rect> clip = std::nullopt);

}  // namespace hefesto::plugin::snapshot

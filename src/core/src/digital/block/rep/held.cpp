// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The full representation held while a block is shown abstract
// (block/rep/held.hpp).
//
// Owner: IMPORT.

#include "digital/block/rep/held.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/change_recorder.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/plane.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::digital {

/// One use of the held top cell, as placed by the GDS read.
struct HeldUse {
  std::string id;
  std::uint32_t child = 0;  // index into HeldFull::children
  db::Transform transform;
  db::ArrayInfo array;
  bool locked = false;
};

struct HeldFull {
  std::string key;  // rep_detail::held_key of the views it was built from
  std::vector<db::Plane> planes;
  std::vector<db::Label> labels;
  std::vector<db::Element> elements;
  db::PropertyStore properties;
  db::CellFlags flags;
  std::int64_t timestamp = 0;
  std::filesystem::path file_path;
  std::vector<std::string> children;  // the child cells' names, by first use
  std::vector<HeldUse> uses;          // in the cell's use order
};

namespace rep_detail {

namespace {

const ViewFile* first_view_file(const Manifest& manifest, std::string_view view) {
  const ViewEntry* entry = manifest.view(view);
  if (entry == nullptr || entry->cornered || entry->files.empty()) {
    return nullptr;
  }
  return &entry->files.front();
}

// The uses of `top` with their children named once each.
void note_uses(const db::CellDef& top, HeldFull& held) {
  std::map<const db::CellDef*, std::uint32_t> index;
  held.uses.reserve(top.uses().size());
  for (const auto& use : top.uses()) {
    const auto [it, added] = index.try_emplace(use->def, static_cast<std::uint32_t>(held.children.size()));
    if (added) {
      held.children.push_back(use->def->name());
    }
    held.uses.push_back(HeldUse{use->id, it->second, use->transform, use->array, use->locked});
  }
}

// The loaded child cells a hold names, or empty when one of them is no
// longer the subcell the store noted for the block's GDS file.
std::vector<db::CellDef*> held_children(editor::EditorState& editor, const BlockStore& store, const HeldFull& held,
                                        const std::string& gds_file) {
  std::vector<db::CellDef*> cells;
  cells.reserve(held.children.size());
  for (const std::string& name : held.children) {
    db::CellDef* cell = editor.cells.find(name);
    const BlockStore::SubcellOrigin* origin = store.subcell(name);
    if (cell == nullptr || !cell->flags().available || origin == nullptr || origin->gds_file != gds_file) {
      return {};
    }
    cells.push_back(cell);
  }
  return cells;
}

// Detaches the library's change recorder while the uses are placed, as the
// GDS read does (UndoDisabled): the restore records nothing.
class RecorderOff {
 public:
  explicit RecorderOff(db::CellLibrary& cells) : cells_(cells), recorder_(cells.recorder()) {
    cells_.set_recorder(nullptr);
  }
  ~RecorderOff() { cells_.set_recorder(recorder_); }
  RecorderOff(const RecorderOff&) = delete;
  RecorderOff& operator=(const RecorderOff&) = delete;

 private:
  db::CellLibrary& cells_;
  db::ChangeRecorder* recorder_;
};

// Re-places the held uses in their order (unlinked ids, as calmaElementSref),
// then links the ids in the use index's order (DBGenerateUniqueIds).
void place_uses(editor::EditorState& editor, const HeldFull& held, const std::vector<db::CellDef*>& children,
                db::CellDef& top) {
  const RecorderOff quiet{editor.cells};
  for (const HeldUse& held_use : held.uses) {
    db::PlaceOptions options;
    options.transform = held_use.transform;
    options.array = held_use.array;
    options.locked = held_use.locked;
    options.link_id = false;
    auto placed = db::place(top, *children[held_use.child], options);
    if (placed.ok()) {
      placed.value()->id = held_use.id;
    }
  }
  (void)db::make_use_ids_unique(top, /*magic_compat=*/true);  // the GDS read's frame (Q-DIGITAL-43)
}

}  // namespace

std::string held_key(const BlockRecord& record) {
  const ViewFile* gds = record.manifest ? first_view_file(*record.manifest, "gds") : nullptr;
  const ViewFile* lef = record.manifest ? first_view_file(*record.manifest, "lef") : nullptr;
  if (gds == nullptr || lef == nullptr) {
    return {};
  }
  return (record.dir / gds->path).generic_string() + "\n" + gds->sha256 + "\n" + lef->sha256;
}

void hold_full(BlockRecord& record, db::CellDef& top, std::string key) {
  auto held = std::make_shared<HeldFull>();
  held->key = std::move(key);
  held->planes.reserve(top.plane_count());
  for (std::size_t i = 0; i < top.plane_count(); ++i) {
    db::Plane empty;
    std::swap(top.plane(static_cast<tech::PlaneId>(i)), empty);
    held->planes.push_back(std::move(empty));
  }
  held->labels = std::move(top.labels());
  top.labels().clear();
  held->elements = std::move(top.elements());
  top.elements().clear();
  held->properties = std::move(top.properties());
  top.properties() = db::PropertyStore{};
  held->flags = top.flags();
  held->timestamp = top.timestamp();
  held->file_path = top.file_path();
  note_uses(top, *held);
  record.held_full = std::move(held);
}

bool restore_full(editor::EditorState& editor, const BlockStore& store, BlockRecord& record, db::CellDef& top,
                  const std::string& key) {
  const std::shared_ptr<HeldFull> held = std::move(record.held_full);
  if (!held || key.empty() || held->key != key || held->planes.size() != top.plane_count()) {
    return false;
  }
  const std::vector<db::CellDef*> children =
      held_children(editor, store, *held, key.substr(0, key.find('\n')));
  if (children.size() != held->children.size()) {
    return false;
  }
  for (std::size_t i = 0; i < held->planes.size(); ++i) {
    top.plane(static_cast<tech::PlaneId>(i)) = std::move(held->planes[i]);
  }
  top.labels() = std::move(held->labels);
  top.elements() = std::move(held->elements);
  top.properties() = std::move(held->properties);
  place_uses(editor, *held, children, top);
  top.flags() = held->flags;  // after the placements, which mark the cell modified
  top.set_timestamp(held->timestamp);
  top.set_file_path(held->file_path);
  return true;
}

}  // namespace rep_detail
}  // namespace hefesto::digital

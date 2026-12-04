// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Detach a block to editable cells (digital/block/rep/detach.hpp).
//
// Owner: PLACE (m10-digital-flow round 1, task 4.6).

#include "digital/block/rep/detach.hpp"

#include <algorithm>
#include <memory>
#include <string>

#include "def/read/undo.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/digital/block/attach/attach.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/place/place.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/undo/undo_log.hpp"

namespace hefesto::digital {

namespace {

bool stripped(std::string_view name) {
  return std::find(rep_detail::kDetachStripped.begin(), rep_detail::kDetachStripped.end(), name) !=
         rep_detail::kDetachStripped.end();
}

db::CellDef* loaded_block(editor::EditorState& editor, std::string_view block) {
  db::CellDef* def = editor.cells.find(block);
  if (def == nullptr && block_store(editor).find(block) != nullptr) {
    (void)block_store(editor).load(editor, block);
    def = editor.cells.find(block);
  }
  return def != nullptr && block_name_of(*def) ? def : nullptr;
}

diag::Status copy_contents(editor::EditorState& editor, const db::CellDef& from, db::CellDef& to) {
  const db::Rect all = db::expand(from.bbox(), 1);
  if (auto copied = db::copy_paint(from, all, db::kIdentity, to, *editor.technology); !copied) {
    return copied;
  }
  to.labels() = from.labels();
  from.properties().for_each([&to](std::string_view name, const db::PropertyValue& value) {
    if (!stripped(name)) {
      db::set_property(to, name, value);  // keeps the FIXED_BBOX flag in step
    }
  });
  for (const auto& use : from.uses()) {
    db::PlaceOptions options;
    options.id = use->id;
    options.transform = use->transform;
    options.array = use->array;
    options.locked = use->locked;
    if (auto placed = db::place(to, *use->def, options); !placed) {
      return placed.error();
    }
  }
  return diag::Done{};
}

}  // namespace

diag::Status detach(editor::EditorState& editor, std::string_view block, std::string_view new_name) {
  db::CellDef* from = loaded_block(editor, block);
  if (from == nullptr) {
    return diag::make(codes::kBadName, "No block named \"" + std::string{block} + "\" is loaded.");
  }
  if (new_name.empty() || editor.cells.find(new_name) != nullptr) {
    return diag::make(codes::kBadName, "Cannot detach block " + std::string{block} + " as \"" +
                                           std::string{new_name} + "\": that cell name is taken.");
  }
  db::CellDef* to = nullptr;
  {
    const undo::ScopedSuspend quiet{editor.undo};
    auto made = editor.cells.create(std::string{new_name}, editor.technology->plane_count());
    if (!made) {
      return made.error();
    }
    to = made.value();
    to->flags().available = true;
    if (auto copied = copy_contents(editor, *from, *to); !copied) {
      (void)editor.cells.remove(*to);
      return copied;
    }
    db::recompute_bbox(*to, editor.drc.compat_settings().magic_compat);
    db::mark_modified(*to);
  }
  editor.undo.record(std::make_unique<def::detail::CreatedCellEvent>(*to));
  return diag::Done{};
}

}  // namespace hefesto::digital

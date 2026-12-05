// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Detach a block to editable cells (digital/block/rep/detach.hpp). The copy
// is one ordinary cell holding the block's paint, its subcells' paint
// flattened in (the subcells are read-only GDS cells that are never saved,
// so a copy that kept their uses would lose them after saving and
// reopening), the top cell's labels and its properties less the block ones.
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

// Paints `from` and, through every use and array element, its subcells
// into `to` under `t`: the block's subcells are read-only GDS cells that are
// never saved, so the editable copy holds their geometry itself.
diag::Status flatten_paint(const tech::Technology& tech, const db::CellDef& from, const db::Transform& t,
                           db::CellDef& to) {
  if (auto copied = db::copy_paint(from, db::expand(from.bbox(), 1), t, to, tech); !copied) {
    return copied;
  }
  for (const auto& use : from.uses()) {
    const db::ArrayInfo& a = use->array;
    for (std::int32_t x = std::min(a.xlo, a.xhi); x <= std::max(a.xlo, a.xhi); ++x) {
      for (std::int32_t y = std::min(a.ylo, a.yhi); y <= std::max(a.ylo, a.yhi); ++y) {
        const db::Transform element = db::compose(t, db::element_transform(*use, x, y));
        if (auto copied = flatten_paint(tech, *use->def, element, to); !copied) {
          return copied;
        }
      }
    }
  }
  return diag::Done{};
}

diag::Status copy_contents(editor::EditorState& editor, const db::CellDef& from, db::CellDef& to) {
  if (auto copied = flatten_paint(*editor.technology, from, db::kIdentity, to); !copied) {
    return copied;
  }
  to.labels() = from.labels();
  from.properties().for_each([&to](std::string_view name, const db::PropertyValue& value) {
    if (!stripped(name)) {
      db::set_property(to, name, value);  // keeps the FIXED_BBOX flag in step
    }
  });
  return diag::Done{};
}

}  // namespace

diag::Status detach(editor::EditorState& editor, std::string_view block, std::string_view new_name) {
  auto loaded = loaded_block_cell(editor, block);
  if (!loaded) {
    return loaded.error();
  }
  const db::CellDef* from = loaded.value();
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

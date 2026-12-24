// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "No fill over" marks (Q-TAPEOUT-49; tasks.md 7.3, the property part):
// HEFESTO_NOFILL on the parent cell holds the marked use ids, separated by
// single spaces, sorted. Ids of uses that no longer exist are dropped when
// the list is read; 65,536 entries and 1 MiB per value at most (Q-TAPEOUT-46,
// TAPEOUT-FILLGEN-003).
// collect_obstructions() (round 3, tasks.md 7.3) gathers what obstructs
// every fill layer: the bounding box of each "no fill over" use, the band of
// the seal ring that tapeout-seal-ring recognises (find_seal_ring, read
// only: the ring's outer rectangle less its inner one, as four rectangles;
// the chip inside the ring is filled) and the caller's reserved regions.
// The recipes' blockage layers are evaluated by each flow itself: the
// wafflefill and metfill styles read them (fillblock, obsm*, obs*), and the
// native flow reads its recipe's blockage layers (tasks.md 8).
//
// Owner: FILLCELL.

#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"

#include <algorithm>
#include <set>
#include <sstream>
#include <variant>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/property.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"

namespace hefesto::tapeout::fill {

namespace {

std::set<std::string> stored_ids(const db::CellDef& parent) {
  std::set<std::string> ids;
  const db::PropertyValue* value = parent.properties().find(kNoFillProperty);
  const auto* text = value != nullptr ? std::get_if<std::string>(value) : nullptr;
  if (text == nullptr) {
    return ids;
  }
  std::istringstream words(*text);
  for (std::string id; words >> id && ids.size() < Limits{}.max_nofill_entries;) {
    ids.insert(id);
  }
  return ids;
}

std::string joined(const std::set<std::string>& ids) {
  std::string out;
  for (const std::string& id : ids) {
    out += (out.empty() ? "" : " ") + id;
  }
  return out;
}

}  // namespace

std::vector<db::Rect> ring_band(const db::Rect& outer, const db::Rect& inner) {
  std::vector<db::Rect> band;
  const auto add = [&](const db::Rect& r) {
    if (r.x0 < r.x1 && r.y0 < r.y1) {
      band.push_back(r);
    }
  };
  add({outer.x0, outer.y0, outer.x1, inner.y0});  // bottom
  add({outer.x0, inner.y1, outer.x1, outer.y1});  // top
  add({outer.x0, inner.y0, inner.x0, inner.y1});  // left
  add({inner.x1, inner.y0, outer.x1, inner.y1});  // right
  return band;
}

diag::Outcome<Obstructions> collect_obstructions(const FillRequest& request) {
  Obstructions out;
  if (request.session == nullptr || request.top == nullptr) {
    out.all_layers = request.reserved;
    return out;
  }
  const db::CellDef& top = *request.top;
  for (const std::string& id : nofill_uses(top)) {
    if (const db::CellUse* use = db::find_use(top, id); use != nullptr) {
      out.all_layers.push_back(use->bbox);
    }
  }
  if (request.session->technology != nullptr) {
    if (std::optional<sealring::place::SealRingInfo> ring = sealring::place::find_seal_ring(*request.session, top)) {
      for (const db::Rect& r : ring_band(ring->outer, ring->inner)) {
        out.all_layers.push_back(r);
      }
    }
  }
  out.all_layers.insert(out.all_layers.end(), request.reserved.begin(), request.reserved.end());
  return out;
}

std::vector<std::string> nofill_uses(const db::CellDef& parent) {
  std::vector<std::string> out;
  for (const std::string& id : stored_ids(parent)) {
    if (db::find_use(parent, id) != nullptr) {
      out.push_back(id);
    }
  }
  return out;
}

diag::Status set_nofill(editor::EditorState& /*session*/, db::CellDef& parent, std::string_view use, bool on) {
  const db::CellUse* found = db::find_use(parent, use);
  if (found == nullptr) {
    return diag::make(codes::kNoFillUse, "No use '" + std::string{use} + "' in cell " + parent.name() + ".");
  }
  std::set<std::string> ids;
  for (std::string& id : nofill_uses(parent)) {  // missing ids are dropped
    ids.insert(std::move(id));
  }
  if (on) {
    ids.insert(found->id);
  } else {
    ids.erase(found->id);
  }
  const Limits limits;
  if (diag::Status count = check_nofill_entries(ids.size(), limits); !count.ok()) {
    return count;
  }
  const std::string value = joined(ids);
  if (diag::Status size = check_property_value(kNoFillProperty, value.size(), limits); !size.ok()) {
    return size;
  }
  db::set_property(parent, kNoFillProperty, ids.empty() ? std::nullopt : std::optional<db::PropertyValue>{value});
  return diag::Done{};
}

}  // namespace hefesto::tapeout::fill

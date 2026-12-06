// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "No fill over" marks (Q-TAPEOUT-49; tasks.md 7.3, the property part):
// HEFESTO_NOFILL on the parent cell holds the marked use ids, separated by
// single spaces, sorted. Ids of uses that no longer exist are dropped when
// the list is read; 65,536 entries and 1 MiB per value at most (Q-TAPEOUT-46,
// TAPEOUT-FILLGEN-003). collect_obstructions() lands with the fill flows
// (tasks.md 5, 7.3) and answers CORE-NOTIMPL-011 until then.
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
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/not_implemented.hpp"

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

diag::Outcome<Obstructions> collect_obstructions(const FillRequest& /*request*/) {
  return not_implemented("fill obstructions");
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

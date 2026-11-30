// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The dataset source of reliability-visualization (reliability_source.hpp;
// openspec/changes/m10-3d-view/design.md D16, task 15.4).
//
// Owner: OVERLAY (round 8).

#include "hefesto/view3d/overlay/reliability_source.hpp"

#include <algorithm>
#include <utility>

#include "view3d/overlay/internal.hpp"

namespace hefesto::view3d::overlay {

DatasetFieldSource::DatasetFieldSource(std::vector<FieldSet> sets) {
  for (FieldSet& set : sets) {
    put(std::move(set));
  }
}

void DatasetFieldSource::put(FieldSet set) {
  const auto same = [&set](const FieldSet& s) { return s.quantity == set.quantity; };
  const auto it = std::find_if(sets_.begin(), sets_.end(), same);
  if (it != sets_.end()) {
    *it = std::move(set);
  } else {
    sets_.push_back(std::move(set));
  }
}

std::vector<FieldQuantity> DatasetFieldSource::quantities() const {
  std::vector<FieldQuantity> out;
  out.reserve(sets_.size());
  for (const FieldSet& s : sets_) {
    out.push_back(s.quantity);
  }
  return out;
}

diag::Outcome<FieldSet> DatasetFieldSource::load(FieldQuantity quantity) const {
  const auto it =
      std::find_if(sets_.begin(), sets_.end(), [quantity](const FieldSet& s) { return s.quantity == quantity; });
  if (it == sets_.end()) {
    return detail::no_field_data("the reliability datasets", quantity, "no producer has handed over this dataset");
  }
  return *it;
}

}  // namespace hefesto::view3d::overlay

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The binding point of reliability-visualization "Overlay datasets" to the
// 3D field overlays (hefesto-3d-visualization "Parasitic and field
// overlays"; openspec/changes/m10-3d-view/design.md D16, task 15.4).
//
// The IR-drop and EM producers (reliability-ir-drop, reliability-em-check)
// do not exist yet. A producer hands its already-made FieldSets (ir.drop,
// ir.current, em.ratio, em.density, em.cut) to a DatasetFieldSource, which
// offers each quantity it holds and returns the set unchanged: the 3D view
// shows the producer's values, keys, regions, run id, unit, qualifier and
// r_warn as given. Native; the same in both magic-compat modes.
//
// Owner: OVERLAY (round 8).

#pragma once

#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/view3d/overlay/field.hpp"

namespace hefesto::view3d::overlay {

class DatasetFieldSource final : public FieldSource {
 public:
  DatasetFieldSource() = default;
  /// A source of `sets` (a later set of a quantity replaces an earlier one).
  explicit DatasetFieldSource(std::vector<FieldSet> sets);

  /// Adds or replaces the set of `set.quantity`.
  void put(FieldSet set);

  /// The quantities held, in the order they were first put.
  [[nodiscard]] std::vector<FieldQuantity> quantities() const override;
  /// The set of `quantity` as handed over; VIEW3D-OVERLAY-005 when none is
  /// held.
  [[nodiscard]] diag::Outcome<FieldSet> load(FieldQuantity quantity) const override;

 private:
  std::vector<FieldSet> sets_;
};

}  // namespace hefesto::view3d::overlay

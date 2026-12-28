// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Overlay datasets (capability reliability-visualization, "Overlay
// datasets"; design D4, D12): the single reader of Q-RELIABILITY-27 for
// the 2D heat map and the 3D overlay. Declared by the scaffold; answers
// CORE-NOTIMPL-017 until the VIS workstream lands it (round 3).
//
// Owner: VIS.

#pragma once

#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/view3d/overlay/field.hpp"

namespace hefesto::reliability {

/// The run's datasets (`ir.drop`, `ir.current`, `em.ratio`, `em.density`,
/// `em.cut`), values copied from the stored files.
[[nodiscard]] diag::Outcome<std::vector<view3d::overlay::FieldSet>> datasets(const StoredRun& run);

}  // namespace hefesto::reliability

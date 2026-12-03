// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The matched name pairs of one compared pair (PairReport::net_pairs,
// device_pairs, device_members; lvs-command "Cross-probing"). Added in M9
// R9 by LVSCMD (additive; one call from lvs/hier/run.cpp).
//
// Owner: LVSCMD.

#pragma once

#include "hefesto/lvs/cmp/compare.hpp"
#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/report/model.hpp"

namespace hefesto::lvs::hier_detail {

/// Fills report.net_pairs, device_pairs and device_members from `matching`
/// (NetIds and instance indices of `cell1` and `cell2`). Entries whose
/// index is out of range are skipped. Changes nothing else in `report`.
void fill_partners(const NetlistDb& db1, CellId cell1, const NetlistDb& db2, CellId cell2, const Matching& matching,
                   PairReport& report);

}  // namespace hefesto::lvs::hier_detail

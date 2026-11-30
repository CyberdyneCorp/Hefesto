// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The residue of a contact type on a plane (DBPlaneToResidue), memoised for
// one pass. Technology::residue_on searches the contact's residues on every
// call, and the node pass (extract/node/regions.cpp) and the capacitance
// passes (extract/cap/cap_context.cpp) ask for the same few pairs for every
// tile and edge. Not thread-safe: one table per pass (extract runs on one
// thread).
//
// Owner: EXTNODE and EXTCAP (shared; INTEGRATION reviews changes).

#pragma once

#include <cstddef>
#include <vector>

#include "hefesto/tech/technology.hpp"

namespace hefesto::extract::detail {

class ResidueTable {
 public:
  ResidueTable() = default;
  /// `plane_count` bounds the memoised planes; a later plane is looked up
  /// each time. A null technology leaves every type as it is.
  ResidueTable(const tech::Technology* technology, std::size_t plane_count)
      : technology_(technology), planes_(plane_count) {}

  /// The type itself for a non-contact, else its residue on `plane`.
  [[nodiscard]] tech::TileType get(tech::TileType type, tech::PlaneId plane) {
    if (technology_ == nullptr || !technology_->is_contact(type)) {
      return type;
    }
    if (type >= tech::kMaxTileTypes || plane >= planes_) {
      return technology_->residue_on(type, plane);
    }
    if (table_.empty()) {
      table_.assign(planes_ * tech::kMaxTileTypes, kUnknown);
    }
    tech::TileType& slot = table_[(static_cast<std::size_t>(plane) * tech::kMaxTileTypes) + type];
    if (slot == kUnknown) {
      slot = technology_->residue_on(type, plane);
    }
    return slot;
  }

 private:
  static constexpr tech::TileType kUnknown = 0xFFFFU;  // no type code reaches it (kMaxTileTypes)
  const tech::Technology* technology_ = nullptr;
  std::size_t planes_ = 0;
  std::vector<tech::TileType> table_;  // empty until the first contact is looked up
};

}  // namespace hefesto::extract::detail

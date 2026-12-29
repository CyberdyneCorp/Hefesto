// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The technology `plowing` section (capability plow, "plowing technology
// section"; openspec/changes/m12-plowing design D5, J3): `fixed`, `covered`
// and `drag` lines of exactly two fields fill the plow type sets, space is
// removed from each list, and at the section's end every contact type is
// added to the fixed set. Errors are Magic's TechError lines as
// PLOW-TECH-001; the line is never rejected (PlowTechLine returns TRUE). The
// lines also stay in the raw section.
//
// Ported from Magic VLSI 8.3.694 plow/PlowTech.c (PlowTechInit, PlowTechLine,
// PlowTechFinal), Copyright (C) 1985, 1990 Regents of the University of
// California (see THIRD_PARTY_NOTICES.md).
//
// Owner: PTECH (openspec/changes/m12-plowing design D3).

#include <string>

#include "tech/build_state.hpp"

namespace hefesto::tech {

namespace {

constexpr std::string_view kPlowTechCode = "PLOW-TECH-001";

}  // namespace

void plowing_init(BuildState& s) {
  s.d.plow_types = PlowTypes{};
}

void plowing_line(BuildState& s, Tokens tokens) {
  if (tokens.size() != 2) {
    s.r().emit(kPlowTechCode, "Malformed line");
    return;
  }
  TypeMask types = name_mask(s.d, tokens[1], s.rep, Noise::error).types;
  types.clear_type(kSpace);  // DBAllButSpaceBits
  PlowTypes& sets = s.d.plow_types;
  const std::string& keyword = tokens[0];
  if (keyword == "fixed") {
    sets.fixed |= types;
  } else if (keyword == "covered") {
    sets.covered |= types;
  } else if (keyword == "drag") {
    sets.drag |= types;
  } else {
    s.r().emit(kPlowTechCode, "Illegal keyword \"" + keyword + "\".");
  }
}

void plowing_final(BuildState& s) {
  PlowTypes& sets = s.d.plow_types;
  sets.contacts = TypeMask{};
  for (std::size_t t = kFirstUserType; t < s.d.num_types && t < kMaxTileTypes; ++t) {
    if (s.d.is_contact[t]) {
      sets.contacts.set(static_cast<TileType>(t));
    }
  }
  sets.fixed |= sets.contacts;
  sets.section_read = true;
}

}  // namespace hefesto::tech

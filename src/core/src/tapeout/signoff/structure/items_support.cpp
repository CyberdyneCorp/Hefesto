// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What the structural items read from the profile: the file stem, the
// grid stub, the boundary layer, the die area of the slot, the table
// options and the glob match of the top rule (see
// hefesto/tapeout/signoff/structure/items.hpp).
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5, D9).

#include <array>
#include <charconv>
#include <string>

#include "hefesto/tapeout/signoff/structure/items.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

struct NamedLayer {
  std::string_view family;
  std::string_view name;
  LayerPair layer;
};

// Built-in boundary layer names until the LAYERS `.lyp` reader resolves them
// (sky130 and IHP prBoundary.boundary; gf180mcu PR_bndry).
constexpr std::array<NamedLayer, 4> kBoundaryNames{{
    {"sky130", "prBoundary.boundary", {235, 4}},
    {"ihp-sg13g2", "prBoundary.boundary", {189, 4}},
    {"sg13cmos5l", "prBoundary.boundary", {189, 4}},
    {"gf180mcu", "PR_bndry", {0, 0}},
}};

constexpr std::array<std::string_view, 4> kFiveNanometreFamilies{"sky130", "gf180mcu", "ihp-sg13g2", "sg13cmos5l"};

std::optional<std::uint64_t> number(std::string_view text) {
  std::uint64_t v = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  if (ec != std::errc{} || end != text.data() + text.size() || text.empty()) {
    return std::nullopt;
  }
  return v;
}

std::optional<DieArea> slot_area(const Slot& slot) {
  if (slot.generator == "waferspace") {
    return waferspace_slot(slot.name);
  }
  return die_area_um(slot.width_um, slot.height_um);
}

}  // namespace

std::string file_stem(std::string_view path) {
  const std::size_t slash = path.find_last_of("/\\");
  std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
  if (name.ends_with(".gz")) {
    name.remove_suffix(3);
  }
  const std::size_t dot = name.find_last_of('.');
  return std::string(dot == std::string_view::npos || dot == 0 ? name : name.substr(0, dot));
}

std::optional<double> builtin_grid_nm(std::string_view family) noexcept {
  for (const std::string_view f : kFiveNanometreFamilies) {
    if (f == family) {
      return 5.0;
    }
  }
  return std::nullopt;
}

std::optional<double> grid_nm_for(const ChecklistProfile& profile) noexcept {
  if (profile.manufacturing_grid_nm && *profile.manufacturing_grid_nm > 0) {
    return static_cast<double>(*profile.manufacturing_grid_nm);
  }
  return builtin_grid_nm(profile.pdk.family);
}

std::optional<LayerPair> parse_layer_pair(std::string_view text) noexcept {
  const std::size_t slash = text.find('/');
  if (slash == std::string_view::npos) {
    return std::nullopt;
  }
  const auto layer = number(text.substr(0, slash));
  const auto type = number(text.substr(slash + 1));
  if (!layer || !type) {
    return std::nullopt;
  }
  return LayerPair{*layer, *type};
}

std::optional<LayerPair> boundary_layer_for(const ChecklistProfile& profile, const StructureInputs& inputs) {
  if (inputs.boundary_layer) {
    return inputs.boundary_layer;
  }
  const std::string& name = profile.layers.boundary;
  if (auto pair = parse_layer_pair(name)) {
    return pair;
  }
  for (const NamedLayer& n : kBoundaryNames) {
    if (n.family == profile.pdk.family && n.name == name) {
      return n.layer;
    }
  }
  return std::nullopt;
}

diag::Outcome<std::optional<DieArea>> die_area_for(const ChecklistProfile& profile, const StructureInputs& inputs) {
  if (profile.slots.empty()) {
    return std::optional<DieArea>{};
  }
  const Slot* chosen = inputs.slot || profile.slots.size() > 1 ? nullptr : &profile.slots.front();
  for (const Slot& s : profile.slots) {
    if (inputs.slot && s.name == *inputs.slot) {
      chosen = &s;
    }
  }
  const std::optional<DieArea> area = chosen ? slot_area(*chosen) : std::nullopt;
  if (!area) {
    const std::string slot = inputs.slot ? *inputs.slot : std::string("(none selected)");
    return diag::make("TAPEOUT-SIGNOFF-118", "The die area of slot " + slot + " is not defined by profile " +
                                                 profile.id + ".");
  }
  return std::optional<DieArea>{area};
}

TableOptions table_options_for(const ChecklistProfile& profile, const StructureInputs& inputs) {
  TableOptions options;
  options.grid_nm = grid_nm_for(profile).value_or(0.0);
  if (const auto boundary = boundary_layer_for(profile, inputs)) {
    options.rectangle_layers.push_back(*boundary);
  }
  return options;
}

bool glob_match(std::string_view pattern, std::string_view name) noexcept {
  // iterative wildcard match with one backtrack point
  std::size_t p = 0;
  std::size_t n = 0;
  std::size_t star = std::string_view::npos;
  std::size_t resume = 0;
  while (n < name.size()) {
    if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == name[n])) {
      ++p;
      ++n;
    } else if (p < pattern.size() && pattern[p] == '*') {
      star = p++;
      resume = n;
    } else if (star != std::string_view::npos) {
      p = star + 1;
      n = ++resume;
    } else {
      return false;
    }
  }
  while (p < pattern.size() && pattern[p] == '*') {
    ++p;
  }
  return p == pattern.size();
}

}  // namespace hefesto::tapeout::signoff::structure

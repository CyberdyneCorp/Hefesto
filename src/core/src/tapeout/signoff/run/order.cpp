// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The default check order and the run order of a profile (spec "Default
// check order"; design D4).
//
// Owner: MODEL.

#include "hefesto/tapeout/signoff/run/order.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace hefesto::tapeout::signoff {

namespace {

using enum Category;
constexpr auto kBlocking = Severity::blocking;

// The spec's list; item 12 has two ids (pins, power-pins), item 14 is one
// `klayout:<deck-id>` item per deck of the profile, item 15 has the Magic
// antenna and the KLayout antenna deck. Items 1-8 cannot be dropped.
constexpr std::array<DefaultItem, 18> kItems = {{
    {1, "top-cell", "GDS readable and single top cell", structure, kBlocking, false, true},
    {2, "top-name", "Top-cell name", structure, kBlocking, false, true},
    {3, "units-origin", "Database unit and origin", structure, kBlocking, false, true},
    {4, "boundary", "Die size, boundary layer and shapes inside the boundary", geometry, kBlocking, false, true},
    {5, "cell-names", "Cell-name legality and uniqueness", structure, kBlocking, false, true},
    {6, "layers", "Layer-map sanity and forbidden layers", structure, kBlocking, false, true},
    {7, "zero-area", "Zero-area shapes and zero-length paths", geometry, kBlocking, false, true},
    {8, "off-grid", "Off-grid vertices", geometry, kBlocking, false, true},
    {9, "seal-ring", "Seal ring presence", manufacturing, kBlocking, true, true},
    {10, "fill", "Fill presence and freshness", manufacturing, kBlocking, true, true},
    {11, "density", "Density", manufacturing, kBlocking, true, true},
    {12, "pins", "Pins", package, kBlocking, true, true},
    {12, "power-pins", "Power pins", package, kBlocking, true, true},
    {13, "magic-drc", "Magic DRC (full style)", drc, kBlocking, true, true},
    {14, "klayout", "KLayout DRC deck (external)", drc, kBlocking, true, false},
    {15, "antenna", "Antenna", electrical, kBlocking, true, true},
    {16, "lvs", "LVS", electrical, kBlocking, true, true},
    {17, "em-ir", "Electromigration and IR drop", electrical, Severity::warning, true, false},
}};

constexpr std::string_view kDeckPrefix = "klayout:";

std::string_view lookup_id(std::string_view id) noexcept {
  return id.starts_with(kDeckPrefix) ? std::string_view{"klayout"} : id;
}

ItemSpec spec_of(const DefaultItem& item) {
  ItemSpec spec;
  spec.id = std::string{item.id};
  spec.title = std::string{item.title};
  spec.category = item.category;
  spec.severity = item.severity;
  spec.optional = item.optional;
  return spec;
}

int position_of(std::string_view id) noexcept {
  const auto item = default_item(id);
  return item ? item->position : 0;
}

bool listed(const std::vector<ItemSpec>& checks, std::string_view id) noexcept {
  return std::any_of(checks.begin(), checks.end(), [id](const ItemSpec& s) { return s.id == id; });
}

// The non-optional default items `checks` leaves out, in default order.
std::vector<const DefaultItem*> missing_required(const std::vector<ItemSpec>& checks) {
  std::vector<const DefaultItem*> missing;
  for (const auto& item : kItems) {
    if (!item.optional && !listed(checks, item.id)) {
      missing.push_back(&item);
    }
  }
  return missing;
}

}  // namespace

std::span<const DefaultItem> default_items() noexcept {
  return kItems;
}

std::optional<DefaultItem> default_item(std::string_view id) noexcept {
  const std::string_view key = lookup_id(id);
  for (const auto& item : kItems) {
    if (item.id == key) {
      return item;
    }
  }
  return std::nullopt;
}

std::vector<ItemSpec> default_checks() {
  std::vector<ItemSpec> checks;
  for (const auto& item : kItems) {
    if (item.in_default_order) {
      checks.push_back(spec_of(item));
    }
  }
  return checks;
}

ItemSpec with_defaults(ItemSpec spec) {
  if (spec.title.empty()) {
    const auto item = default_item(spec.id);
    spec.title = item && item->id != "klayout" ? std::string{item->title} : spec.id;
  }
  return spec;
}

std::vector<ItemSpec> run_order(const ChecklistProfile& profile) {
  if (profile.checks.empty()) {
    return default_checks();
  }
  const auto missing = missing_required(profile.checks);
  std::vector<ItemSpec> order;
  std::size_t next_missing = 0;
  for (const auto& spec : profile.checks) {
    const int position = position_of(spec.id);
    while (position > 0 && next_missing < missing.size() && missing[next_missing]->position < position) {
      order.push_back(spec_of(*missing[next_missing++]));
    }
    order.push_back(with_defaults(spec));
  }
  while (next_missing < missing.size()) {
    order.push_back(spec_of(*missing[next_missing++]));
  }
  return order;
}

bool is_stop_item(std::string_view id) noexcept {
  return id == "top-cell" || id == "top-name" || id == "units-origin";
}

}  // namespace hefesto::tapeout::signoff

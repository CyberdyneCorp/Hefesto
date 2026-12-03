// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The default check order (capability tapeout-signoff-checklist "Default
// check order", "Checklist model"; openspec/changes/m13-tapeout-signoff/
// design.md D4): the spec's 17 positions with their stable ids, titles,
// categories and default severities, the optional flag that lets a profile
// drop an item, and the stop rule of items 1 to 3.
//
// Owner: MODEL.

#pragma once

#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"

namespace hefesto::tapeout::signoff {

/// One stable item of the default order.
struct DefaultItem {
  int position = 0;  // the spec's 1..17 list position
  std::string_view id;
  std::string_view title;
  Category category = Category::structure;
  Severity severity = Severity::blocking;
  bool optional = false;          // a profile may drop it
  bool in_default_order = true;   // em-ir appears only when a profile enables it
};

/// Every stable id except the per-deck `klayout:<deck-id>` items, in order.
[[nodiscard]] std::span<const DefaultItem> default_items() noexcept;
/// The stable item `id` (a `klayout:<deck-id>` item answers the position-14 entry).
[[nodiscard]] std::optional<DefaultItem> default_item(std::string_view id) noexcept;

/// The default checklist (no deck items, no em-ir).
[[nodiscard]] std::vector<ItemSpec> default_checks();

/// `spec` with its unset title filled from the default table (or the id).
[[nodiscard]] ItemSpec with_defaults(ItemSpec spec);

/// The run order of a profile: its checks in profile order, each with its
/// defaults; an empty list is the default checklist, and a non-optional
/// default item the profile leaves out is inserted before the first later
/// default item (a profile may drop optional items only).
[[nodiscard]] std::vector<ItemSpec> run_order(const ChecklistProfile& profile);

/// True for `top-cell`, `top-name` and `units-origin`: a blocking failure
/// stops the run.
[[nodiscard]] bool is_stop_item(std::string_view id) noexcept;

}  // namespace hefesto::tapeout::signoff

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Item 5 on the structure table: cell-name legality and uniqueness (see
// hefesto/tapeout/signoff/structure/items.hpp). The renamed-on-export
// finding is LAYERS' (export-dependent findings, Q-TAPEOUT-59).
//
// A PDK library cell is recognised by its name starting with an installed
// library's name (`sky130_fd_sc_hd__inv_1`) or with that library's family
// namespace, the library name up to and including its first '_'
// (`sg13g2_inv_1` of `sg13g2_stdcell`).
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5).

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

#include "hefesto/tapeout/signoff/structure/items.hpp"
#include "hefesto/tapeout/signoff/structure/messages.hpp"
#include "items_internal.hpp"

namespace hefesto::tapeout::signoff::structure {

namespace {

std::string lower(std::string_view s) {
  std::string out(s);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

bool is_pdk_cell(std::string_view name, const std::vector<std::string>& libraries) {
  return std::any_of(libraries.begin(), libraries.end(), [&](const std::string& lib) {
    const std::size_t underscore = lib.find('_');
    const std::string_view space =
        underscore == std::string::npos ? std::string_view(lib) : std::string_view(lib).substr(0, underscore + 1);
    return !lib.empty() && (name.starts_with(lib) || name.starts_with(space));
  });
}

void legality(ItemBuilder& item, const StructureInfo& s, const ChecklistProfile& profile) {
  for (const char c : {'#', '/'}) {
    if (s.name.find(c) != std::string::npos) {
      item.error("TAPEOUT-SIGNOFF-120", messages::invalid_character(s.name, c));
    }
  }
  const auto limit = profile.cell_names ? profile.cell_names->max_length : std::nullopt;
  if (limit && s.name.size() > *limit) {
    item.error("TAPEOUT-SIGNOFF-121", messages::name_too_long(s.name, *limit));
  }
  if (s.definitions > 1) {
    item.error("TAPEOUT-SIGNOFF-122", messages::duplicate_name(s.name, s.definitions));
  }
}

/// Names that differ only in case, with different content: one warning
/// per name against the first of its group.
void case_collisions(ItemBuilder& item, const StructureTable& table) {
  std::map<std::string, std::uint32_t> first;
  for (std::uint32_t i = 0; i < table.structures.size(); ++i) {
    const StructureInfo& s = table.structures[i];
    if (s.definitions == 0) {
      continue;
    }
    const auto [it, inserted] = first.try_emplace(lower(s.name), i);
    const StructureInfo& f = table.structures[it->second];
    if (!inserted && f.content_hash != s.content_hash) {
      item.warn("TAPEOUT-SIGNOFF-123", messages::case_collision(f.name, s.name));
    }
  }
}

void prefix_rule(ItemBuilder& item, const StructureTable& table, const ChecklistProfile& profile,
                 const StructureInputs& inputs) {
  const auto top = single_top(table);
  if (!profile.cell_names || !profile.cell_names->prefix || !top) {
    return;
  }
  const std::string& top_name = table.structures[*top].name;
  const std::string& rule = *profile.cell_names->prefix;
  const std::string prefix = rule == "top" ? top_name + "_" : rule;
  for (std::uint32_t i = 0; i < table.structures.size(); ++i) {
    const StructureInfo& s = table.structures[i];
    if (i == *top || s.definitions == 0 || s.name.starts_with(prefix) || is_pdk_cell(s.name, inputs.pdk_libraries)) {
      continue;
    }
    item.warn("TAPEOUT-SIGNOFF-124", messages::missing_prefix(s.name, prefix));
  }
}

}  // namespace

ItemResult check_cell_names(const StructureTable& table, const ChecklistProfile& profile,
                            const StructureInputs& inputs) {
  ItemBuilder item("cell-names", table.max_listed);
  for (const StructureInfo& s : table.structures) {
    if (s.definitions > 0) {
      legality(item, s, profile);
    }
  }
  case_collisions(item, table);
  prefix_rule(item, table, profile, inputs);
  return std::move(item).done();
}

}  // namespace hefesto::tapeout::signoff::structure

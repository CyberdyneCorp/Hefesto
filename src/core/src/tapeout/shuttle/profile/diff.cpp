// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What changed between two profile versions ("Profile update"); see diff.hpp.
//
// Owner: PROFILE.

#include "hefesto/tapeout/shuttle/profile/diff.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace hefesto::tapeout::shuttle {

namespace {

/// Matches the items of two lists by `key` and records added, removed and
/// changed (same key, different value) names.
template <typename T, typename Key>
NamedChanges diff_list(const std::vector<T>& from, const std::vector<T>& to, Key key) {
  NamedChanges out;
  const auto find = [&key](const std::vector<T>& list, const std::string& name) {
    return std::find_if(list.begin(), list.end(), [&](const T& item) { return key(item) == name; });
  };
  for (const T& item : to) {
    const auto old = find(from, key(item));
    if (old == from.end()) {
      out.added.push_back(key(item));
    } else if (!(*old == item)) {
      out.changed.push_back(key(item));
    }
  }
  for (const T& item : from) {
    if (find(to, key(item)) == to.end()) {
      out.removed.push_back(key(item));
    }
  }
  return out;
}

std::vector<std::string> diff_layers(const LayerRules& from, const LayerRules& to) {
  std::vector<std::string> out;
  const auto note = [&out](bool differs, const char* name) {
    if (differs) {
      out.emplace_back(name);
    }
  };
  note(from.valid != to.valid, "valid");
  note(from.forbidden != to.forbidden, "forbidden");
  note(from.boundary != to.boundary, "boundary");
  note(from.pin_layers != to.pin_layers, "pin_layers");
  note(from.power_pins != to.power_pins, "power_pins");
  return out;
}

std::vector<std::string> diff_requires(const Requires& from, const Requires& to) {
  std::vector<std::string> out;
  const auto note = [&out](bool differs, const char* name) {
    if (differs) {
      out.emplace_back(name);
    }
  };
  note(from.seal_ring != to.seal_ring, "seal_ring");
  note(from.fill != to.fill, "fill");
  note(from.lvs != to.lvs, "lvs");
  note(from.origin_zero != to.origin_zero, "origin_zero");
  note(from.dbu_0_001 != to.dbu_0_001, "dbu_0_001");
  note(from.seal_ring_cell != to.seal_ring_cell, "seal_ring_cell");
  note(from.fill_cell != to.fill_cell, "fill_cell");
  note(from.identification_cells != to.identification_cells, "identification_cells");
  note(from.identification_option != to.identification_option, "identification_option");
  return out;
}

std::vector<std::string> diff_members(const ProgramProfile& from, const ProgramProfile& to) {
  std::vector<std::string> out;
  const auto note = [&out](bool differs, const char* name) {
    if (differs) {
      out.emplace_back(name);
    }
  };
  note(from.pdk != to.pdk, "pdk");
  note(from.top != to.top, "top");
  note(from.metadata != to.metadata, "metadata_schema");
  return out;
}

/// The ids of `list` that `other` also has, in `list`'s order.
std::vector<std::string> shared_ids(const std::vector<CheckItem>& list, const std::vector<CheckItem>& other) {
  std::vector<std::string> out;
  for (const CheckItem& item : list) {
    if (std::any_of(other.begin(), other.end(), [&item](const CheckItem& o) { return o.id == item.id; })) {
      out.push_back(item.id);
    }
  }
  return out;
}

std::string joined(const std::vector<std::string>& names) {
  std::string out;
  for (const std::string& name : names) {
    out += (out.empty() ? "" : ", ") + name;
  }
  return out;
}

/// "<label>: added a, b; removed c; changed d" or empty when nothing changed.
std::string changes_line(const char* label, const NamedChanges& changes) {
  std::string out;
  for (const auto& [verb, names] : {std::pair{"added", &changes.added}, std::pair{"removed", &changes.removed},
                                    std::pair{"changed", &changes.changed}}) {
    if (!names->empty()) {
      out += (out.empty() ? "" : "; ") + std::string{verb} + " " + joined(*names);
    }
  }
  return out.empty() ? out : std::string{label} + ": " + out;
}

}  // namespace

bool ProfileDiff::empty() const noexcept {
  return members.empty() && slots.empty() && checks.empty() && !checks_reordered && package.empty() &&
         layers.empty() && requirements.empty();
}

std::string ProfileDiff::summary() const {
  std::string out = id + " version " + std::to_string(from_version) + " -> " + std::to_string(to_version);
  if (empty()) {
    return out + ": no change to pdk, top, slots, layers, checks, package, requires or metadata_schema";
  }
  std::vector<std::string> lines;
  if (!members.empty()) {
    lines.push_back("changed " + joined(members));
  }
  lines.push_back(changes_line("slots", slots));
  if (!layers.empty()) {
    lines.push_back("layers: changed " + joined(layers));
  }
  lines.push_back(changes_line("checks", checks));
  if (checks_reordered) {
    lines.emplace_back("checks: order changed");
  }
  lines.push_back(changes_line("package", package));
  if (!requirements.empty()) {
    lines.push_back("requires: changed " + joined(requirements));
  }
  for (const std::string& line : lines) {
    if (!line.empty()) {
      out += "\n" + line;
    }
  }
  return out;
}

ProfileDiff diff_profiles(const ProgramProfile& from, const ProgramProfile& to) {
  ProfileDiff out;
  out.id = to.id;
  out.from_version = from.version;
  out.to_version = to.version;
  out.slots = diff_list(from.slots, to.slots, [](const Slot& slot) { return slot.name; });
  out.checks = diff_list(from.checks, to.checks, [](const CheckItem& check) { return check.id; });
  out.checks_reordered = shared_ids(from.checks, to.checks) != shared_ids(to.checks, from.checks);
  out.package = diff_list(from.package, to.package, [](const PackageEntry& entry) { return entry.path; });
  out.layers = diff_layers(from.layers, to.layers);
  out.requirements = diff_requires(from.requirements, to.requirements);
  out.members = diff_members(from, to);
  return out;
}

}  // namespace hefesto::tapeout::shuttle

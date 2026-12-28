// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// merge3() (openspec/changes/m10-diff-collab design D7): the reads, the
// technology checks, the common grid, then the paint and record merges and
// the result writer of merge_detail.
//
// Owner: MERGE.

#include "hefesto/collab/merge/merge.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/snapshot/grid.hpp"
#include "hefesto/tech/technology.hpp"
#include "merge_detail.hpp"

namespace hefesto::collab {

namespace {

constexpr std::array<const char*, 3> kSideNames = {"base", "ours", "theirs"};

struct ReadSides {
  std::array<Snapshot, 3> snapshots;  // base, ours, theirs
  std::vector<diag::Diagnostic> diagnostics;
};

// COLLAB-MERGE-004, naming the format error or the limit that stopped the
// read (the last error diagnostic of the side).
diag::Diagnostic unreadable(const char* side, const std::string& cell, const std::vector<diag::Diagnostic>& read) {
  std::string why;
  for (const diag::Diagnostic& d : read) {
    if (d.severity == diag::Severity::error) {
      why = d.text;
    }
  }
  return diag::make(codes::kMergeRead, "The " + std::string{side} + " side of " + cell +
                                           " cannot be read completely; nothing is merged" +
                                           (why.empty() ? std::string{} : " (" + why + ")"));
}

diag::Outcome<ReadSides> read_sides(const std::array<std::string_view, 3>& texts, const MergeOptions& options) {
  ReadSides out;
  for (std::size_t i = 0; i < texts.size(); ++i) {
    SnapshotRead read = read_snapshot(texts[i], ReadOptions{options.cell, options.magic_compat, options.limits});
    for (diag::Diagnostic& d : read.diagnostics) {
      d.text = std::string{kSideNames[i]} + ": " + d.text;
      out.diagnostics.push_back(std::move(d));
    }
    if (read.snapshot.partial || read.snapshot.truncated) {
      return unreadable(kSideNames[i], options.cell, out.diagnostics);
    }
    out.snapshots[i] = std::move(read.snapshot);
  }
  return out;
}

ConflictSide tech_side(const Snapshot& s) {
  return ConflictSide{s.tech, {}};
}

// A merge that keeps ours' text with one conflict of `kind`.
MergeResult ours_kept(std::string_view ours, const ReadSides& sides, std::string kind, std::string where) {
  const auto& [base, mine, theirs] = sides.snapshots;
  MergeResult r;
  r.text = std::string{ours};
  r.scale = mine.grid;
  r.diagnostics = sides.diagnostics;
  r.conflicts.push_back(
      Conflict{std::move(kind), std::move(where), std::nullopt, tech_side(mine), tech_side(theirs), tech_side(base)});
  return r;
}

// The kind of conflict that stops the merge before any paint is looked at,
// or empty.
std::string technology_problem(const ReadSides& sides, const tech::Technology* tech, std::string& where) {
  const auto& [base, ours, theirs] = sides.snapshots;
  if (base.tech != ours.tech || ours.tech != theirs.tech) {
    where = {};
    return "technology";
  }
  if (tech == nullptr) {
    where = ours.tech;
    return "no-technology";
  }
  if (!ours.tech.empty() && ours.tech != tech->name()) {
    where = tech->name();  // the technology found does not match the files
    return "technology";
  }
  return {};
}

diag::Status to_common_grid(ReadSides& sides) {
  const std::array<Grid, 3> grids = {sides.snapshots[0].grid, sides.snapshots[1].grid, sides.snapshots[2].grid};
  const auto grid = common_grid(grids);
  if (!grid.ok()) {
    return grid.error();
  }
  for (Snapshot& s : sides.snapshots) {
    if (auto scaled = rescale(s, grid.value()); !scaled.ok()) {
      return scaled.error();
    }
  }
  return diag::Done{};
}

}  // namespace

std::string tech_line_of(std::string_view mag_text) {
  const SnapshotRead read = read_snapshot(mag_text, ReadOptions{});
  return read.snapshot.tech;
}

diag::Outcome<MergeResult> merge3(std::string_view base, std::string_view ours, std::string_view theirs,
                                  const tech::Technology* tech, const MergeOptions& options) {
  auto read = read_sides({base, ours, theirs}, options);
  if (!read.ok()) {
    return read.error();
  }
  ReadSides& sides = read.value();
  std::string where;
  if (std::string kind = technology_problem(sides, tech, where); !kind.empty()) {
    return ours_kept(ours, sides, std::move(kind), std::move(where));
  }
  if (auto grid = to_common_grid(sides); !grid.ok()) {
    return grid.error();
  }
  const merge_detail::Sides three{sides.snapshots[0], sides.snapshots[1], sides.snapshots[2]};
  Snapshot merged;
  merged.cell = options.cell;
  merged.tech = three.ours.tech.empty() ? tech->name() : three.ours.tech;
  merged.grid = three.ours.grid;
  MergeResult result;
  result.scale = merged.grid;
  result.diagnostics = std::move(sides.diagnostics);
  merge_detail::merge_paint(three, *tech, merged, result.conflicts);
  merge_detail::merge_records(three, merged, result.conflicts);
  auto text = merge_detail::write_result(merged, *tech);
  if (!text.ok()) {
    return text.error();
  }
  result.text = std::move(text.value());
  return result;
}

}  // namespace hefesto::collab

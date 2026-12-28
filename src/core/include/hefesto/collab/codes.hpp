// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Constants of the COLLAB-* diagnostic codes (src/core/src/collab/codes.cpp,
// docs/diagnostics/codes/collab.md; openspec/changes/m10-diff-collab
// design.md D13, D15). Never renumber or reuse a code once released.
//
// Owner: SCAFFOLD; each module adds the constants of its own fragment.

#pragma once

#include <string_view>

namespace hefesto::collab::codes {

// COLLAB-SNAP (snapshot/, SNAPSHOT).
inline constexpr std::string_view kSnapFormat = "COLLAB-SNAP-001";     // format error: partial read
inline constexpr std::string_view kSnapRecord = "COLLAB-SNAP-002";     // a record skipped, reading continues
inline constexpr std::string_view kSnapOverflow = "COLLAB-SNAP-003";   // common-grid overflow

// COLLAB-DIFF (diff/, regions/, report/, cmd/, DIFF).
inline constexpr std::string_view kDiffSide = "COLLAB-DIFF-001";       // side not found or unreadable
inline constexpr std::string_view kDiffUsage = "COLLAB-DIFF-002";      // usage of `diff` / `hefesto-cli diff`
inline constexpr std::string_view kDiffReport = "COLLAB-DIFF-003";     // the text form (console output)
inline constexpr std::string_view kDiffCancelled = "COLLAB-DIFF-004";  // cancelled, nothing reported
inline constexpr std::string_view kDiffWrite = "COLLAB-DIFF-005";      // the JSON report cannot be written

// COLLAB-MERGE (merge/, MERGE; R2; the CLI's merge and git setup).
inline constexpr std::string_view kMergeTechnology = "COLLAB-MERGE-001";
inline constexpr std::string_view kMergeNoTechnology = "COLLAB-MERGE-002";
inline constexpr std::string_view kMergeWrite = "COLLAB-MERGE-003";
inline constexpr std::string_view kMergeRead = "COLLAB-MERGE-004";       // a side read partially
inline constexpr std::string_view kMergeUsage = "COLLAB-MERGE-005";      // usage of merge / git setup
inline constexpr std::string_view kMergeConflict = "COLLAB-MERGE-006";   // one conflict line
inline constexpr std::string_view kMergeSidecar = "COLLAB-MERGE-007";    // sidecar read back
inline constexpr std::string_view kMergeGitSetup = "COLLAB-MERGE-008";   // git setup failed

// COLLAB-GIT (git/, GIT; R3). `git:` sides answer kGitUnavailable until then.
// 002 and 003 are left to the GIT workstream: design D9 names them for the
// killed call while D13 gives the same two limits COLLAB-LIMIT-006/-007.
inline constexpr std::string_view kGitVersion = "COLLAB-GIT-001";
inline constexpr std::string_view kGitUnavailable = "COLLAB-GIT-004";

// COLLAB-SYNC (platform file versions and hook C1, SYNC; R3).
inline constexpr std::string_view kSyncChanged = "COLLAB-SYNC-001";
inline constexpr std::string_view kSyncConflictUnreadable = "COLLAB-SYNC-002";

// COLLAB-LIMIT ("Diff and merge input limits", Q-COLLAB-21), in the order
// of the requirement's table.
inline constexpr std::string_view kLimitRects = "COLLAB-LIMIT-001";
inline constexpr std::string_view kLimitChanges = "COLLAB-LIMIT-002";
inline constexpr std::string_view kLimitRegions = "COLLAB-LIMIT-003";
inline constexpr std::string_view kLimitCells = "COLLAB-LIMIT-004";
inline constexpr std::string_view kLimitSidecar = "COLLAB-LIMIT-005";
inline constexpr std::string_view kLimitGitOutput = "COLLAB-LIMIT-006";
inline constexpr std::string_view kLimitGitDuration = "COLLAB-LIMIT-007";

}  // namespace hefesto::collab::codes

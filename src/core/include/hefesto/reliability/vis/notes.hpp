// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Review notes of violations (capability reliability-visualization, "Review
// notes"; openspec/changes/m10-reliability design D12, Q-RELIABILITY-24):
// `reliability/<run-id>/review.json`, an array of `{key, status, comment,
// author, time}` whose key is (net, layer, rule id, box rounded to
// 0.01 µm), so a note is found again in a later run of the same cell. A
// note changes nothing of the run and is not a sign-off waiver.
//
// Owner: VIS.

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/reliability/vis/browser.hpp"

namespace hefesto::reliability {

struct NoteKey {
  std::string net;
  std::string layer;  // the device for an IR violation
  std::string rule_id;
  std::array<std::int64_t, 4> box{};  // x1, y1, x2, y2 in 0.01 µm

  friend auto operator<=>(const NoteKey&, const NoteKey&) = default;
};

[[nodiscard]] NoteKey note_key(const BrowserRow& row);

struct ReviewNote {
  NoteKey key;
  std::string status;  // `reviewed`
  std::string comment;
  std::string author;  // the display name of the user settings; may be empty
  std::string time;    // UTC, ISO 8601
};

/// A `review.json` text. REL-LIMIT-005 above the size limit, REL-VIS-003
/// when it is malformed.
[[nodiscard]] diag::Outcome<std::vector<ReviewNote>> parse_notes(std::string_view text, const Limits& limits = {});
/// The text of `notes` in key order, two-space indentation.
[[nodiscard]] std::string render_notes(const std::vector<ReviewNote>& notes);

/// A note shown for a violation; `from_run` names the earlier run it was
/// carried from, empty for a note of the run itself.
struct ShownNote {
  ReviewNote note;
  std::string from_run;
};

/// The notes of the violations `rows` of `run`: the run's own, else the
/// newest earlier run's of the same cell and kind (in the same folder) that
/// has the key. An earlier run's unreadable file is skipped; the run's own
/// is an error.
[[nodiscard]] diag::Outcome<std::map<NoteKey, ShownNote>> shown_notes(platform::FileSystem& files,
                                                                      const StoredRun& run,
                                                                      const std::vector<BrowserRow>& rows,
                                                                      const Limits& limits = {});

/// Marks `row` of `run` reviewed: adds the note, or replaces the one with
/// its key. `author` is the settings' display name, empty when none is set;
/// it is never taken from the operating system. A file that cannot be read
/// back is left as it is (the error is returned); REL-LIMIT-005 when the
/// file would pass the limit.
[[nodiscard]] diag::Status mark_reviewed(platform::FileSystem& files, const StoredRun& run, const BrowserRow& row,
                                         std::string comment, std::string author,
                                         std::chrono::system_clock::time_point now, const Limits& limits = {});

}  // namespace hefesto::reliability

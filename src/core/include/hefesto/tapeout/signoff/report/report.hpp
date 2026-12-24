// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Run folders and reports (capability tapeout-signoff-checklist "Sign-off
// reports", "Run folders and report details", "Sign-off input safety and
// limits"; openspec/changes/m13-tapeout-signoff/design.md D11,
// Q-TAPEOUT-55, -63, -66).
//
// A run lives in `<base>/<run-id>/` with `results.json`, `results.md` and
// `results.xml`; `<base>/latest.json` names the newest completed run and
// is replaced last. Every file goes through a temporary file in the same
// folder and a rename (the pattern of plot::io::AtomicFile, reimplemented
// here because plot/ is another change's area). Runs are kept until the
// user deletes them.
//
// The writers are pure functions of (RunResult, ChecklistProfile,
// WaiverEvaluation). results.json is schema 1 with keys in a fixed order;
// every timestamp, duration and host name is inside a `timing` object, so
// two runs on the same inputs agree byte for byte once those are removed.
//
// Owner: REPORT.

#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"
#include "hefesto/tapeout/signoff/waivers/waivers.hpp"

namespace hefesto::tapeout::signoff {

/// The longest run id (Q-TAPEOUT-63).
inline constexpr std::size_t kMaxRunIdLength = 64;
/// The highest clash suffix tried (`-2` .. `-999`).
inline constexpr int kMaxRunIdClash = 999;

/// `<UTC yyyymmddThhmmssZ>-<first 12 hex digits of input_sha256>`.
[[nodiscard]] std::string make_run_id(std::chrono::system_clock::time_point utc, std::string_view input_sha256);
/// 1..64 characters of [0-9A-Za-z-].
[[nodiscard]] bool is_valid_run_id(std::string_view id) noexcept;

class RunFolder {
 public:
  /// Picks the run id from `clock` and `key` (`-2`, `-3`, ... on a clash
  /// with an existing folder; TAPEOUT-SIGNOFF-555 past -999) and creates
  /// `<base>/<id>/` (TAPEOUT-SIGNOFF-550).
  [[nodiscard]] static diag::Outcome<RunFolder> create(platform::FileSystem& files, const platform::Path& base,
                                                       const RunKey& key, platform::Clock& clock);

  [[nodiscard]] const std::string& id() const noexcept { return id_; }
  [[nodiscard]] const platform::Path& path() const noexcept { return path_; }
  [[nodiscard]] const platform::Path& base() const noexcept { return base_; }

  /// Writes `<folder>/<name>` through `<name>.tmp` and a rename; on failure
  /// the temporary file is removed and an existing file is unchanged
  /// (TAPEOUT-SIGNOFF-550).
  [[nodiscard]] diag::Status write_atomic(std::string_view name, std::string_view data) const;

 private:
  RunFolder(platform::FileSystem& files, platform::Path base, std::string id);

  platform::FileSystem* files_;
  platform::Path base_;
  std::string id_;
  platform::Path path_;
};

/// Writes `data` to `path` through `<path>.tmp` and a rename (TAPEOUT-SIGNOFF-550).
[[nodiscard]] diag::Status write_file_atomic(platform::FileSystem& files, const platform::Path& path,
                                             std::string_view data);

/// The three report files of a run (results.json, results.md, results.xml).
[[nodiscard]] diag::Status write_reports(const RunFolder& folder, const RunResult& run,
                                         const ChecklistProfile& profile, const WaiverEvaluation& waivers);

/// results.json (schema 1; Q-TAPEOUT-66).
/// The result the reports show for `item` (Q-TAPEOUT-321): `waived` when a
/// failure or warning of a waivable item is covered by its waivers, else
/// the evaluated result. results.json keeps the evaluated result as
/// `evaluated_result`, which read_results_json reads back.
[[nodiscard]] Result reported_result(const ItemResult& item, const WaiverEvaluation& waivers) noexcept;

void write_results_json(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers,
                        std::ostream& out);
/// results.md: the `| Check | Result |` table in run order, then one
/// section per item that did not pass with its first 50 messages.
void write_results_md(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers,
                      std::ostream& out);
/// results.xml: JUnit testsuites/testsuite/testcase (Q-TAPEOUT-66 mapping).
void write_results_xml(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers,
                       std::ostream& out);

/// XML text and attribute escaping: `<>&"'` as entities, control
/// characters other than tab, LF and CR (and invalid UTF-8 bytes) as U+FFFD.
[[nodiscard]] std::string xml_escape(std::string_view text);

/// Limits of files read back (Q-TAPEOUT-63).
struct ResultsLimits {
  std::size_t max_bytes = std::size_t{256} << 20U;  // 256 MiB
};

/// A results.json read back (the run; `ready` and the blocking ids as recorded).
struct ResultsFile {
  RunResult run;
  bool ready = false;
  std::vector<std::string> blocking;
};

/// Parses results.json text (TAPEOUT-SIGNOFF-552 over the cap, -553 malformed).
[[nodiscard]] diag::Outcome<ResultsFile> read_results_json(std::string_view json, const ResultsLimits& limits = {});
/// Reads `<run folder>/results.json`, never more than the cap.
[[nodiscard]] diag::Outcome<ResultsFile> load_results_json(platform::FileSystem& files, const platform::Path& path,
                                                           const ResultsLimits& limits = {});

/// `signoff/latest.json`.
struct LatestRecord {
  std::string run_id;
  std::string input_sha256;
  friend bool operator==(const LatestRecord&, const LatestRecord&) = default;
};

/// Replaces `<base>/latest.json` (only for a `complete` run; an incomplete
/// run never becomes the current one: returns Done without writing).
[[nodiscard]] diag::Status write_latest(platform::FileSystem& files, const platform::Path& base,
                                        const RunResult& run);
/// `<base>/latest.json` text (TAPEOUT-SIGNOFF-552, -554).
[[nodiscard]] diag::Outcome<LatestRecord> read_latest_json(std::string_view json, const ResultsLimits& limits = {});
/// Reads `<base>/latest.json`; nullopt when there is none.
[[nodiscard]] diag::Outcome<std::optional<LatestRecord>> read_latest(platform::FileSystem& files,
                                                                     const platform::Path& base,
                                                                     const ResultsLimits& limits = {});

}  // namespace hefesto::tapeout::signoff

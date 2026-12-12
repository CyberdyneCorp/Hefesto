// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What Hefesto writes about runs (capability digital-flow-run
// "Reproducibility record", "Hefesto data of a design", "Cancellation";
// design D9; Q-DIGITAL-22, -23, -35):
//   <design>/runs/<tag>/hefesto-run.json        the only file Hefesto writes in a run directory
//   <design>/.hefesto/digital.json              labels, kept marks (and the RESULTS gate set)
//   <design>/.hefesto/runs/<tag>/process.json   PID, PGID, start time, launch time
//   <design>/.hefesto/runs/<tag>/hefesto-stdout.log
// JSON files are UTF-8, two-space indentation, sorted keys, one trailing LF,
// written atomically. Every reader is bounded (run/limits.hpp).
//
// Owner: RUN.

#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/install/install.hpp"
#include "hefesto/digital/run/host.hpp"
#include "hefesto/digital/run/launch.hpp"
#include "hefesto/digital/run/limits.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::run {

/// `<design>/runs/<tag>`, `<design>/.hefesto/runs/<tag>` and friends.
[[nodiscard]] platform::Path run_dir(const platform::Path& design_dir, std::string_view tag);
[[nodiscard]] platform::Path data_dir(const platform::Path& design_dir, std::string_view tag);
[[nodiscard]] platform::Path record_path(const platform::Path& design_dir, std::string_view tag);
[[nodiscard]] platform::Path stdout_log_path(const platform::Path& design_dir, std::string_view tag);
[[nodiscard]] platform::Path process_path(const platform::Path& design_dir, std::string_view tag);
[[nodiscard]] platform::Path design_data_path(const platform::Path& design_dir);

/// The inputs of a run (Q-DIGITAL-35).
struct InputHashes {
  std::map<std::string, std::string> files;  // design-relative path -> SHA-256
  std::vector<std::string> skipped;          // outside, symbolic links, directories (sorted)

  friend bool operator==(const InputHashes&, const InputHashes&) = default;
};

/// Hashes every regular file the configuration text names through `dir::`
/// (also inside conditional sections): `*`, `?` and `[...]` expand within one
/// path component, relative to the design directory; paths that leave it,
/// symbolic links and directories are listed under `skipped`.
/// DIGITAL-RUN-018 above limits.input_files matches (before any hashing).
[[nodiscard]] diag::Outcome<InputHashes> hash_inputs(std::string_view config_text, const platform::Path& design_dir,
                                                     platform::FileSystem& fs, const RunLimits& limits = {});

/// fnmatch-style matching of one path component (`*`, `?`, `[...]`, `[!...]`);
/// a leading dot is matched only by a leading dot in the pattern.
[[nodiscard]] bool glob_match(std::string_view pattern, std::string_view name) noexcept;

/// hefesto-run.json.
struct RunRecord {
  int format = 1;
  std::string hefesto_version;
  std::string tag;
  install::LaunchMode mode = install::LaunchMode::native;
  std::string target;   // executable path or flake reference
  std::string version;  // LibreLane version
  std::vector<std::string> argv;
  PdkChoice pdk;
  std::string config_path;
  std::string config_sha256;
  InputHashes inputs;
  std::string status;              // "running" until the run ends, then a status_name()
  std::optional<int> exit_status;  // nullopt while running and when unknown
  std::string started;             // ISO 8601 with offset
  std::string ended;               // "" while running

  friend bool operator==(const RunRecord&, const RunRecord&) = default;
};

[[nodiscard]] std::string record_json(const RunRecord& record);
[[nodiscard]] diag::Outcome<RunRecord> parse_record(std::string_view text, const RunLimits& limits = {});
[[nodiscard]] diag::Status write_record(platform::FileSystem& fs, const platform::Path& design_dir,
                                        const RunRecord& record);
[[nodiscard]] diag::Outcome<RunRecord> read_record(platform::FileSystem& fs, const platform::Path& design_dir,
                                                   std::string_view tag, const RunLimits& limits = {});

/// What a rerun would change against the record (DIGITAL-RUN-011 lines):
/// installation version, PDK commit, configuration hash, each input added,
/// removed or changed.
[[nodiscard]] std::vector<std::string> rerun_differences(const RunRecord& recorded, std::string_view version,
                                                         std::string_view store_commit,
                                                         std::string_view config_sha256, const InputHashes& inputs);

/// process.json.
[[nodiscard]] std::string process_json(const ProcessRecord& record);
[[nodiscard]] diag::Outcome<ProcessRecord> parse_process(std::string_view text, const RunLimits& limits = {});
[[nodiscard]] diag::Outcome<ProcessRecord> read_process(platform::FileSystem& fs, const platform::Path& design_dir,
                                                        std::string_view tag, const RunLimits& limits = {});

/// .hefesto/digital.json: labels and kept marks are RUN's; every other
/// member (the RESULTS gate set) is kept as read. A member named `consent`
/// is never read as consent (Q-DIGITAL-22).
class DesignData {
 public:
  /// A missing file is empty; an unreadable or malformed one is empty with
  /// a warning in `notes` (the caller falls back to the defaults).
  [[nodiscard]] static DesignData load(platform::FileSystem& fs, const platform::Path& design_dir,
                                       const RunLimits& limits = {});
  [[nodiscard]] static diag::Outcome<DesignData> parse(std::string_view text, const RunLimits& limits = {});

  [[nodiscard]] std::optional<std::string> label(std::string_view tag) const;
  [[nodiscard]] bool kept(std::string_view tag) const;
  void set_label(std::string_view tag, std::string_view label);  // "" removes it
  void set_kept(std::string_view tag, bool kept);
  void forget(std::string_view tag);  // a deleted run

  [[nodiscard]] std::string text() const;
  [[nodiscard]] diag::Status save(platform::FileSystem& fs, const platform::Path& design_dir) const;

  std::vector<diag::Diagnostic> notes;

 private:
  std::map<std::string, std::string> labels_;
  std::set<std::string> kept_;
  std::string others_ = "{}";  // the other members, as JSON text
};

/// ISO 8601 local time with offset, `2026-11-06T14:03:09+01:00`.
[[nodiscard]] std::string iso_local(std::chrono::system_clock::time_point time);

}  // namespace hefesto::digital::run

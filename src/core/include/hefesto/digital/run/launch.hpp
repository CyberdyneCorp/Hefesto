// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PDK selection, run tags and the argument vector (capability
// digital-flow-run "PDK selection through the PDK manager", "Launch",
// "Resuming a run", "Consent and isolation"; design D9; Q-DIGITAL-2, -24,
// -25, -36). Pure functions over their inputs: the PDK store is read into a
// PdkInventory by the caller, the clock is injected.
//
// Owner: RUN.

#pragma once

#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/install/install.hpp"
#include "hefesto/digital/run/host.hpp"
#include "hefesto/digital/run/limits.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::run {

/// One installed version of a PDK variant in the store.
struct PdkVariantEntry {
  std::string family;   // "sky130"
  std::string variant;  // "sky130A"
  std::string commit;   // open_pdks (or IHP) commit of that version
  bool enabled = false;  // linked at <root>/<variant>
  std::vector<std::string> libraries;

  friend bool operator==(const PdkVariantEntry&, const PdkVariantEntry&) = default;
};

/// What the PDK store holds.
struct PdkInventory {
  platform::Path root;
  std::vector<PdkVariantEntry> entries;
};

/// The PDK store as the PDK manager finds it under `root` (the `pdk-root`
/// setting; nullopt: PDK_ROOT, else ~/.ciel).
[[nodiscard]] PdkInventory read_pdk_inventory(platform::FileSystem& fs, const std::optional<platform::Path>& root);

/// The PDK of a run, as launched and recorded.
struct PdkChoice {
  std::string store_root;
  std::string family;
  std::string variant;
  std::string scl;                         // "" = LibreLane's default library
  std::string store_commit;                // the enabled version's commit
  std::optional<std::string> expected_commit;  // from pdk_hashes.yaml; nullopt = unknown

  friend bool operator==(const PdkChoice&, const PdkChoice&) = default;
};

/// The outcome of choosing a PDK: the choice, the warnings to confirm
/// (DIGITAL-RUN-005 commit mismatch) and notes (expected commit unknown).
struct PdkSelection {
  PdkChoice choice;
  std::vector<diag::Diagnostic> confirm;
  std::vector<diag::Diagnostic> notes;
};

/// Chooses `variant` (and `scl`) from the store: DIGITAL-RUN-004 when the
/// variant or library is not installed (the caller offers the PDK manager's
/// install, Q-DIGITAL-36), DIGITAL-RUN-025 when a version other than the
/// enabled one was requested (`commit`, "" = the enabled one). Compares the
/// store commit with `expected` (the family's pdk_hashes.yaml entry).
[[nodiscard]] diag::Outcome<PdkSelection> select_pdk(const PdkInventory& store, std::string_view variant,
                                                     std::string_view scl, std::string_view commit,
                                                     const std::optional<std::map<std::string, std::string>>& hashes);

/// The steps the user restricted ("Launch" item 5).
struct StepRestriction {
  std::optional<std::string> from;
  std::optional<std::string> to;
  std::vector<std::string> skip;
  std::optional<std::string> only;

  friend bool operator==(const StepRestriction&, const StepRestriction&) = default;
};

struct RunRequest {
  platform::Path design_dir;   // absolute
  platform::Path config_file;  // absolute
  std::string tag;
  std::optional<std::string> flow;
  StepRestriction steps;
  std::optional<unsigned> jobs;
  /// Container mode: directories of macro views outside the design
  /// directory (the design directory and the PDK root are added).
  std::vector<std::string> macro_dirs;

  friend bool operator==(const RunRequest&, const RunRequest&) = default;
};

/// The process of a run: the argument vector in the spec's order, the
/// design directory as working directory, and the login environment plus
/// the installation's overrides with PDK_ROOT and PDK. `stdout_path` is
/// left for the caller (Hefesto's per-run data).
[[nodiscard]] diag::Outcome<FlowLaunch> build_launch(const install::Installation& installation,
                                                     const RunRequest& request, const PdkChoice& pdk,
                                                     const Environment& environment);

/// The container mounts of "Consent and isolation": the design directory,
/// the PDK store root and each macro directory outside the design directory,
/// without duplicates, in that order.
[[nodiscard]] std::vector<std::string> container_mounts(const RunRequest& request, const PdkChoice& pdk);

/// `RUN_%Y-%m-%d_%H-%M-%S` of `time` in local time.
[[nodiscard]] std::string format_tag(std::chrono::system_clock::time_point time);

/// The tag for a new run: format_tag(clock), with `_2`, `_3`, ... appended
/// while `<runs_dir>/<tag>` exists. DIGITAL-RUN-018 after limits.tag_suffixes.
[[nodiscard]] diag::Outcome<std::string> next_tag(platform::Clock& clock, const platform::Path& runs_dir,
                                                  platform::FileSystem& fs, const RunLimits& limits = {});

/// A tag Hefesto accepts from the user or a run directory name: one path
/// component of [A-Za-z0-9._-], not starting with a dot.
[[nodiscard]] bool valid_tag(std::string_view tag) noexcept;

}  // namespace hefesto::digital::run

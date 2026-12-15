// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Input limits of the run workstream (capability digital-flow-run "Flow
// input limits"; Q-DIGITAL-18, approved 2026-12-03; design D15): the same
// fixed values in both magic-compat modes. At a limit the read stops with
// DIGITAL-RUN-018 naming the limit and the value; nothing is written and no
// process is started. The crafted-input limits after the spec table were
// added by m10-digital-flow round 2 under the user's standing rule for input
// limits (Q-DIGITAL-70, approved 2026-12-05). Tests may lower a limit; the
// product uses the defaults.
//
// Owner: RUN.

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "hefesto/digital/limits.hpp"

namespace hefesto::digital::run {

/// The information code of run notes (launch, headless progress and status,
/// warnings confirmed by `--allow-external-flow`); digital/codes.hpp has the others.
inline constexpr std::string_view kRunNote = "DIGITAL-RUN-012";

struct RunLimits {
  // Spec table ("Flow input limits").
  std::uint64_t config_bytes = 16 * kMiB;    // the configuration file read for input hashing
  std::uint64_t run_json_bytes = 64 * kMiB;  // resolved.json, state_out.json, hefesto-run.json, digital.json
  std::size_t step_dirs = 10'000;            // step directories per run
  std::size_t runs_listed = 10'000;          // runs listed per design
  std::size_t input_files = 100'000;         // dir:: input files hashed per run
  std::uint64_t login_env_bytes = 1 * kMiB;  // login-environment output
  // Crafted-input limits (Q-DIGITAL-70).
  std::size_t json_depth = 64;                      // nesting of any run JSON file
  std::uint64_t process_json_bytes = 64 * kKiB;     // .hefesto/runs/<tag>/process.json
  std::uint64_t version_output_bytes = 64 * kKiB;   // `--bare-version` standard output and error
  std::uint64_t pdk_hashes_bytes = 1 * kMiB;        // the installation's pdk_hashes.yaml
  std::uint64_t input_file_bytes = 8 * kGiB;        // one hashed input file
  std::uint64_t log_tail_bytes = 64 * kKiB;         // the flow.log tail kept for display
  std::uint64_t settings_bytes = 1 * kMiB;          // one flow-* JSON value in the user settings
  std::size_t installations = 256;                  // registered installations
  std::size_t metrics = 100'000;                    // live metrics read from one state_out.json
  std::size_t tag_suffixes = 10'000;                // `_2` .. `_<n>` run-tag collision suffixes tried
  std::size_t tree_entries = 1'000'000;             // entries visited when deleting or sizing one run

  friend bool operator==(const RunLimits&, const RunLimits&) = default;
};

/// Timeouts and the cancellation schedule of the spec ("Flow installation",
/// "Launch", "Cancellation", "Progress reporting").
inline constexpr std::chrono::seconds kVersionTimeout{60};
inline constexpr std::chrono::seconds kLoginEnvTimeout{10};
inline constexpr std::chrono::seconds kCancelStep{10};
inline constexpr std::chrono::milliseconds kWatchInterval{250};

}  // namespace hefesto::digital::run

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --signoff <file> [--profile <id|file>] [--pdk <variant>]
// [--out <dir>]`
// (capability tapeout-signoff-checklist "Sign-off command and headless
// mode"; openspec/changes/m13-tapeout-signoff/design.md D3 CMD,
// Q-TAPEOUT-67): one headless run through the same path as `signoff run`,
// with the POSIX tool runner for KLayout decks (the executable from the
// setting `signoff.klayout_path`, else `klayout`; the timeout from
// `signoff.klayout_timeout_s`, else 4 hours). Exit status: 0 ready, 1
// complete but not ready, 2 usage or input error (unknown profile,
// unreadable input; no run folder is created), 3 the run could not complete
// (cancelled, reports not written).
//
// Owner: CMD (m13-tapeout-signoff).

#pragma once

#include <filesystem>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tapeout/signoff/klayout/evaluator.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::cli {

struct SignoffModeOptions {
  std::filesystem::path input;
  std::optional<std::string> profile;
  std::optional<std::filesystem::path> out;
  std::optional<std::string> pdk{};  // --pdk <variant>; else the profile's first installed one (Q-TAPEOUT-345)
  friend bool operator==(const SignoffModeOptions&, const SignoffModeOptions&) = default;
};

/// The KLayout settings of `--setting` pairs (`signoff.klayout_path`,
/// `signoff.klayout_timeout_s`); invalid values keep the defaults.
[[nodiscard]] tapeout::signoff::KlayoutSettings klayout_settings(
    const std::vector<std::pair<std::string, std::string>>& settings);

/// Installs the POSIX tool runner and `klayout` as this process's sign-off
/// host, so that `signoff run` in scripts runs KLayout decks too.
void install_cli_signoff_host(const tapeout::signoff::KlayoutSettings& klayout);

/// Runs the checklist headless; prints the run id, state, blocking items, PDK variant
/// and report folder to `out`, diagnostics to `sink`; the exit status above.
/// `session` is the started editor: the em-ir item finds the saved layouts
/// its stored runs are compared with through its search paths (nullptr: the
/// item is not available).
[[nodiscard]] int run_signoff_mode(const SignoffModeOptions& options, platform::PlatformServices services,
                                   bool magic_compat, const tapeout::signoff::KlayoutSettings& klayout,
                                   diag::DiagnosticSink& sink, std::ostream& out,
                                   const editor::EditorState* session = nullptr);

}  // namespace hefesto::cli

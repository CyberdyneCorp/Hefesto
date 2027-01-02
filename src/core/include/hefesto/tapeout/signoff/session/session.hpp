// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sign-off session (capability tapeout-signoff-checklist "Sign-off run
// isolation and execution"; openspec/changes/m13-tapeout-signoff/design.md
// D7, Q-TAPEOUT-57): a fresh editor state with its own command registry,
// dispatcher and project settings, the pinned PDK's technology
// (`<pdk_root>/<variant>/libs.tech/magic/<variant>.tech`), and the input
// read back with `gds read` (mask hints on) or `oasis read`. It never
// touches the user's session.
//
// - open() fails with TAPEOUT-SIGNOFF-250 when the technology file is
//   missing or does not load, and -251 when the input cannot be read back.
// - unread_layers() lists the `<layer>/<datatype>` pairs the read-back
//   reported as unknown (Q-TAPEOUT-59), sorted.
// - load_top() loads the top cell expanded in a window of the session
//   (`drc check` and `antennacheck` act on the window's root).
// - run() runs a command line in the session.
//
// Owner: ENGINE.

#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/services.hpp"

namespace hefesto::db {
class CellDef;
}  // namespace hefesto::db

namespace hefesto::editor {
struct EditorState;
}  // namespace hefesto::editor

namespace hefesto::tapeout::signoff {

struct RunRequest;  // run/run.hpp

struct SessionOptions {
  bool magic_compat = true;  // the caller's magic-compat mode (the DRC engine reads it)
};

class SignoffSession {
 public:
  SignoffSession(const SignoffSession&) = delete;
  SignoffSession& operator=(const SignoffSession&) = delete;
  virtual ~SignoffSession();

  /// Opens a session for `request` with its own editor state, command
  /// registry and dispatcher; never touches the user's session.
  [[nodiscard]] static diag::Outcome<std::unique_ptr<SignoffSession>> open(const RunRequest& request,
                                                                           platform::PlatformServices services,
                                                                           const SessionOptions& options = {});

  /// The session before the read-back: the request's technology loaded and a
  /// window open, no layout read (m10-reliability: the em-ir item compares
  /// stored runs with the saved layout, not with the stream file).
  [[nodiscard]] static diag::Outcome<std::unique_ptr<SignoffSession>> open_technology(
      const RunRequest& request, platform::PlatformServices services, const SessionOptions& options = {});

  /// Loads the cell `top` and everything below it from the files the
  /// session's search paths find; a subcell without a file is left unread.
  [[nodiscard]] diag::Outcome<db::CellDef*> load_saved(std::string_view top);

  /// Runs `line` (`;`-separated); the first failure, else the last result.
  [[nodiscard]] cmd::CommandResult run(std::string_view line);

  /// Loads `top` expanded in a window of the session; its cell, or the failure.
  [[nodiscard]] diag::Outcome<db::CellDef*> load_top(std::string_view top);

  /// The cell load_top() loaded, or nullptr.
  [[nodiscard]] db::CellDef* root() const noexcept;
  [[nodiscard]] editor::EditorState& editor() noexcept;
  [[nodiscard]] const std::vector<std::string>& unread_layers() const noexcept;
  /// The CIF output scale: microns per internal unit (`cif scale out`).
  [[nodiscard]] double output_scale();

 private:
  struct Impl;
  explicit SignoffSession(std::unique_ptr<Impl> impl);
  diag::Status open_window();
  std::unique_ptr<Impl> impl_;
};

/// `word` quoted for SignoffSession::run (double quotes; `"` and `\` escaped).
[[nodiscard]] std::string quote_word(std::string_view word);

/// The technology file of a request: `<pdk_root>/<variant>/libs.tech/magic/<variant>.tech`.
[[nodiscard]] platform::Path technology_path(const RunRequest& request);

}  // namespace hefesto::tapeout::signoff

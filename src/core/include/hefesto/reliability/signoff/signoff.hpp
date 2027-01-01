// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The optional sign-off checklist item "Electromigration and IR drop"
// (`em-ir`; capability reliability-em-check, "Sign-off checklist item";
// openspec/changes/m10-reliability design D14): a provider of
// tapeout/signoff whose result comes from the newest stored runs of the
// checked top cell.
//
// Owner: SIGNOFF.

#pragma once

#include <functional>
#include <string>
#include <utility>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/platform/session_log.hpp"
#include "hefesto/reliability/store/design.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::reliability {

/// The item's result, in this order:
///  - `fail` (the profile's severity decides fail or warning) when the
///    newest non-stale EM run has a `fail` item, or the newest IR run has a
///    budget violation;
///  - `not-applicable` when the PDK has no EM rules and the cell has no IR run;
///  - `not-run` when a run is missing or stale;
///  - `pass`.
/// The messages name the runs and the qualifiers `estimated` and
/// `approximate`; the fingerprint names the runs and whether they are
/// stale, so an edit makes the checklist's item stale.
///
/// A `not-run` message says why a run is stale. What the runs are compared
/// with is the DesignSource's design.
class ReliabilityItemProvider final : public tapeout::signoff::ReliabilityProvider {
 public:
  /// Gives the design state for a checklist of `top`; called once for each
  /// evaluation, on the thread that runs the checklist.
  using DesignSource =
      std::function<DesignSnapshot(const tapeout::signoff::ProviderInput* input, platform::FileSystem& files,
                                   const std::string& top)>;

  /// `editor` is the session the runs are compared with (not owned; used on
  /// the calling thread); `project` its folder (empty: the working folder).
  explicit ReliabilityItemProvider(const editor::EditorState& editor, platform::Path project = {},
                                   platform::Path app_storage = platform::default_storage_dir());
  explicit ReliabilityItemProvider(DesignSource design, platform::Path project = {},
                                   platform::Path app_storage = platform::default_storage_dir())
      : design_(std::move(design)), project_(std::move(project)), app_storage_(std::move(app_storage)) {}

  [[nodiscard]] tapeout::signoff::ProviderOutcome run(const tapeout::signoff::ProviderInput& input) override;

  /// The outcome for top cell `top` now; its fingerprint is what a caller
  /// puts into tapeout::signoff::CurrentInputs to see whether the item of
  /// an earlier checklist run is stale.
  [[nodiscard]] tapeout::signoff::ProviderOutcome evaluate(platform::FileSystem& files, const std::string& top,
                                                           const tapeout::signoff::ItemSpec& spec,
                                                           const tapeout::signoff::ProviderInput* input = nullptr) const;

 private:
  DesignSource design_;
  platform::Path project_;
  platform::Path app_storage_;
};

/// Registers the item's provider for a checklist run of `editor`'s session
/// on the calling thread (`signoff run`).
void register_signoff_item(tapeout::signoff::ProviderRegistry& registry, editor::EditorState& editor,
                           platform::Path project = {});

/// Registers a checklist run's providers.
using RegisterProviders = std::function<void(tapeout::signoff::ProviderRegistry&)>;

/// For a checklist run on another thread (the desktop's Sign-off panel):
/// copies the design state of `editor` now, on the calling thread, and
/// returns the registration, which no longer uses `editor`. A top cell that
/// is not open in the session gives `not-run`.
[[nodiscard]] RegisterProviders snapshot_signoff_item(const editor::EditorState& editor, platform::FileSystem& files,
                                                      platform::Path project = {});

/// For a checklist run without a session (`hefesto-cli --signoff`): the
/// stored runs are compared with the saved layout of the top cell, found
/// through the search paths of `editor` and loaded with the technology of
/// the checklist's pinned PDK in a session of its own. Without that
/// technology or a saved layout every run counts as stale. `editor` is not
/// changed and must outlive the run.
[[nodiscard]] RegisterProviders saved_signoff_item(const editor::EditorState& editor,
                                                   platform::PlatformServices services, bool magic_compat,
                                                   platform::Path project = {});

}  // namespace hefesto::reliability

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

#include <string>
#include <utility>

#include "hefesto/platform/file_system.hpp"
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
class ReliabilityItemProvider final : public tapeout::signoff::ReliabilityProvider {
 public:
  /// `editor` is the session the runs are compared with (not owned; used on
  /// the calling thread); `project` its folder (empty: the working folder).
  explicit ReliabilityItemProvider(editor::EditorState& editor, platform::Path project = {},
                                   platform::Path app_storage = platform::Path{".hefesto-app"})
      : editor_(editor), project_(std::move(project)), app_storage_(std::move(app_storage)) {}

  [[nodiscard]] tapeout::signoff::ProviderOutcome run(const tapeout::signoff::ProviderInput& input) override;

  /// The outcome for top cell `top` now; its fingerprint is what a caller
  /// puts into tapeout::signoff::CurrentInputs to see whether the item of
  /// an earlier checklist run is stale.
  [[nodiscard]] tapeout::signoff::ProviderOutcome evaluate(platform::FileSystem& files, const std::string& top,
                                                           const tapeout::signoff::ItemSpec& spec) const;

 private:
  editor::EditorState& editor_;
  platform::Path project_;
  platform::Path app_storage_;
};

/// Registers the item's provider for a checklist run of `editor`'s session.
void register_signoff_item(tapeout::signoff::ProviderRegistry& registry, editor::EditorState& editor,
                           platform::Path project = {});

}  // namespace hefesto::reliability

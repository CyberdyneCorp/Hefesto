// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Consent to run the flow (capability digital-flow-run "Consent and
// isolation"; design D9; Q-DIGITAL-22, -65). Consent is keyed by the pair
// (installation version, canonical design directory) and kept in the user
// layer of the settings stack (`flow-consent`), never in a project or design
// directory: a `consent` member of `.hefesto/digital.json` is never read.
//
// Owner: RUN.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::run {

/// The design directory as consent keys it: absolute, symbolic links resolved.
[[nodiscard]] std::string canonical_design(const platform::Path& design_dir);

[[nodiscard]] bool has_consent(const app::SettingsStack& stack, std::string_view version,
                               const platform::Path& design_dir);
void record_consent(app::SettingsStack& stack, std::string_view version, const platform::Path& design_dir);

/// The text of the consent dialog: the executable, its version, the argument
/// vector, the design directory, and the statement that the flow runs with
/// the user's permissions and may access the network.
[[nodiscard]] std::string consent_text(std::string_view executable, std::string_view version,
                                       const std::vector<std::string>& argv, const platform::Path& design_dir);

}  // namespace hefesto::digital::run

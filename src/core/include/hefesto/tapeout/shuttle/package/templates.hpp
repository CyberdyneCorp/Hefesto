// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Program files bundled in the core at configure time (design D2, task
// 3.6): the IHP Open-Silicon-MPW TRL templates
// (assets/tapeout/shuttle/templates/ihp-openmpw/TRL-templates/*.md,
// Apache-2.0 @ 18b9e30f), which an IHP package copies as
// `doc/TRL-<kind>.md` from the source `TRL-templates/TRL-<kind>.md`.
//
// Owner: PACKAGE.

#pragma once

#include <optional>
#include <string_view>

namespace hefesto::tapeout::shuttle {

/// The bundled file named `source` ("TRL-templates/TRL-Analog.md"), or
/// nullopt when none is bundled under that name.
[[nodiscard]] std::optional<std::string_view> bundled_template(std::string_view source);

}  // namespace hefesto::tapeout::shuttle

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to digital/run: the bundled step lists
// (assets/digital/librelane-<version>-steps.json), embedded by
// digital/run/sources.cmake into a generated source file so every platform
// has them without an install path.
//
// Owner: RUN.

#pragma once

#include <string_view>

namespace hefesto::digital::run::detail {

/// The step-list asset of `version`; empty for a version without one.
[[nodiscard]] std::string_view bundled_step_list_text(std::string_view version) noexcept;

}  // namespace hefesto::digital::run::detail

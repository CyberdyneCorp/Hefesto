// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `plow` command (capability plow, "plow command"; openspec/changes/
// m12-plowing design D10), registered in the layout client.
//
// Owner: CMD (openspec/changes/m12-plowing design D3).

#pragma once

#include <span>
#include <string_view>

namespace hefesto::cmd {
class CommandRegistry;
}

namespace hefesto::plow {

/// Registers `plow` in the layout client; false if the name is taken.
bool register_plow_command(cmd::CommandRegistry& registry);

/// Magic's cmdPlowOption table (help text and Lookup() order).
[[nodiscard]] std::span<const std::string_view> plow_options() noexcept;

}  // namespace hefesto::plow

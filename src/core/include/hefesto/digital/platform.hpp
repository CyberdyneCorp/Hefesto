// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The host platform as the digital area sees it (Q-DIGITAL-1: the flow,
// block import and block update are desktop-only; stored blocks and runs
// load on every platform). The default is the build's platform; a session
// may override it (tests use the iPadOS flag on the desktop build: DF-IMP-15).
//
// Owner: SCAFFOLD.

#pragma once

#include <cstdint>

namespace hefesto::digital {

enum class HostPlatform : std::uint8_t { desktop, ipados };

/// The build's platform: ipados on an iOS-family Apple build, else desktop.
[[nodiscard]] HostPlatform build_platform() noexcept;

}  // namespace hefesto::digital

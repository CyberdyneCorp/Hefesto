// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `sealring` command (capability tapeout-seal-ring "Seal ring command";
// openspec/changes/m13-tapeout-sealring design.md D9, Q-TAPEOUT-40), a
// Hefesto-native command with no magic-compat branch:
//   sealring recipes
//   sealring generate <recipe> <width> [<height>] [-outer] [-separation <µm>]
//                     [-dir <path>] [-force] [-exact] [-magic]
//   sealring wrap [<recipe>] [-force]
//   sealring find [<cell>]
//
// Owner: CMD.

#pragma once

#include "hefesto/cmd/registry.hpp"

namespace hefesto::tapeout::sealring {

[[nodiscard]] bool register_sealring_commands(cmd::CommandRegistry& registry);

}  // namespace hefesto::tapeout::sealring

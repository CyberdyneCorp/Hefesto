// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to tapeout/sealring/cmd: the `sealring wrap` and `sealring find`
// subcommands (place_commands.cpp), dispatched by commands.cpp.
// Owner: CMD.

#pragma once

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::tapeout::sealring::detail {

/// `sealring wrap [<recipe>] [-force]`: Tcl result the new top cell's name.
[[nodiscard]] cmd::CommandResult run_wrap(cmd::CommandContext& ctx, editor::EditorState& editor,
                                          const cmd::Invocation& inv);

/// `sealring find [<cell>]`: `{recipe instance {ox1 oy1 ox2 oy2} {ix1 iy1
/// ix2 iy2}}` in µm ("%.3f"), or an empty list.
[[nodiscard]] cmd::CommandResult run_find(const editor::EditorState& editor, const cmd::Invocation& inv);

}  // namespace hefesto::tapeout::sealring::detail

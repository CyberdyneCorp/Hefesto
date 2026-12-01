// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The session's netlist environment as `schematic netlist`, `check` and
// `deck` build it (capability schematic-command; schematic-symbols-and-
// libraries "tcleval values"): the session's search path, the platform
// files, the active PDK root (`$PDK_ROOT` of portable netlist paths), the Tcl
// bridge over a sandboxed interpreter holding the xschem procedures and the
// session's `xschemrc` files, and the front end's Interrupt.
//
// Added in the M9 R5 fix pass (review of PR #155, finding 6) so that the
// other in-memory netlisters of a schematic, the LVS `.sch` side and the
// `sim dut schematic <file>` source, netlist in the same environment as the
// `schematic` command (they had no Tcl bridge, no PDK root and no
// Interrupt). Additive; the command's own runs are unchanged.
//
// Owner: CMD (M8); added by M9 R5 MAPS/SCHEMSIM as an open item for CMD.

#pragma once

#include <functional>

#include "hefesto/platform/file_system.hpp"

namespace hefesto::cmd {
class CommandContext;
}

namespace hefesto::schem {

struct Session;
class SymbolCache;
struct NetlistEnvironment;

/// What runs inside the environment.
using EnvironmentBody = std::function<void(const NetlistEnvironment&)>;

/// Runs a body in the session's netlist environment for a top document in
/// `folder` (where `abs_sym_path` and the `xschemrc` files resolve), with
/// `symbols` as the symbol cache. Empty: the caller builds a bare
/// environment (no Tcl bridge, no PDK root, no Interrupt).
using EnvironmentScope =
    std::function<void(SymbolCache& symbols, const platform::Path& folder, const EnvironmentBody& body)>;

/// The environment scope of `session` in `ctx`. Both must outlive the scope.
[[nodiscard]] EnvironmentScope session_environment(cmd::CommandContext& ctx, Session& session);

}  // namespace hefesto::schem

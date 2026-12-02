// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The entry points of the structural Verilog, `.sim` and legacy `.ext`
// readers (lvs-netlist-input "Structural Verilog input", ".sim input",
// "Legacy .ext input"; tasks.md 6.3). read_netlist() handles limits, file
// numbers, re-reads and the rollback of a failed read, then calls one of
// these with the file's bytes. Private to lvs/read.
//
// Owner: LVSREAD.

#pragma once

#include <string>
#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/read/reader.hpp"

namespace hefesto::lvs::read {

/// Reads structural Verilog into file number `file`; returns the file's
/// top cell (the last module defined, else the empty cell named after the
/// file).
[[nodiscard]] diag::Outcome<CellId> read_verilog(NetlistDb& db, const ReadOptions& options, FileNumber file,
                                                 const std::string& name, std::string_view bytes);

/// Reads a `.sim` file: one cell named after the file.
[[nodiscard]] diag::Outcome<CellId> read_sim(NetlistDb& db, const ReadOptions& options, FileNumber file,
                                             const std::string& name, std::string_view bytes);

/// Reads a legacy `.ext` file: one cell named after the file; each `use`
/// reads the child's `.ext` file next to it and flattens it in (Q-LVS-1:
/// `device` records create no device, in both netgen-compat modes).
[[nodiscard]] diag::Outcome<CellId> read_ext(NetlistDb& db, const ReadOptions& options, FileNumber file,
                                             const std::string& name, std::string_view bytes);

/// The primitive model cell named `letter` (`n`, `p`, `e`, `b`, `c`, `r`,
/// `z`) of the .sim record table in `file`, created on first use.
CellId sim_model(NetlistDb& db, FileNumber file, char letter);

}  // namespace hefesto::lvs::read

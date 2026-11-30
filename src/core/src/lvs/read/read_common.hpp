// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Helpers shared by the LVS readers (SPICE/CDL, Verilog, .sim, .ext):
// include paths, number text, the binary-input test, duplicate names and
// the replacement of a placeholder by a later definition
// (lvs-netlist-input "SPICE lexical structure", "SPICE subcircuit
// definitions", "Globals, includes and parameters"). Private to lvs/read.
//
// Owner: LVSREAD.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/read/reader.hpp"

namespace hefesto::lvs::read {

/// The path an include names: quotes stripped, `~` expanded through the
/// host (Q-LVS-14), a relative path joined to the including file's folder.
[[nodiscard]] diag::Outcome<std::string> include_path(const ReadOptions& options, std::string_view including_file,
                                                      std::uint32_t line, std::string_view raw);

/// The shortest text that reads back as `value` within 15 significant
/// digits (`%.15g`), independent of the C locale.
[[nodiscard]] std::string format_number(double value);

/// The "Binary input" test of one token. netgen-compat OFF (the spec rule):
/// the token has bytes of 0x80 and above and is shorter than four times
/// their count. ON (the NG-NAME-03 capture: netgen reads `n\xc3\xa9t1`):
/// bytes that form a well-formed UTF-8 sequence are not counted.
[[nodiscard]] bool looks_binary(std::string_view token, bool netgen_compat) noexcept;

/// Ports named 1, 2, ... (or one proxy port): a placeholder made by a
/// positional call.
[[nodiscard]] bool numbered_ports(const Cell& cell);

/// `<name>[[k]]` with the smallest k >= 0 not in use in `file`.
[[nodiscard]] std::string duplicate_name(const NetlistDb& db, const std::string& name, FileNumber file);

/// A placeholder that a definition is about to replace: its port names and
/// the instances of it that exist now. Once the definition is complete,
/// finish() moves each recorded instance's connections from the old port
/// order to the new one: by position for numbered ports, else by name.
class PlaceholderReplacement {
 public:
  PlaceholderReplacement(const NetlistDb& db, CellId placeholder);

  void finish(NetlistDb& db) const;
  [[nodiscard]] CellId cell() const noexcept { return cell_; }

 private:
  CellId cell_;
  bool by_position_;
  std::vector<std::string> old_ports_;
  std::vector<std::pair<CellId, std::size_t>> instances_;
};

/// Empties a cell for a new definition (ports, nets, instances, properties
/// and the placeholder flag).
void clear_definition(Cell& cell);

}  // namespace hefesto::lvs::read

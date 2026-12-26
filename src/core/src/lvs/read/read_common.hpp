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
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/read/reader.hpp"

namespace hefesto::lvs::read {

/// The path an include names: quotes stripped, `~` expanded through the
/// host (Q-LVS-14), a relative path joined to the including file's folder.
[[nodiscard]] diag::Outcome<std::string> include_path(const ReadOptions& options, std::string_view including_file,
                                                      std::uint32_t line, std::string_view raw);

/// `raw` without the quote characters `'`, `"` and `` ` `` around it.
[[nodiscard]] std::string strip_quotes(std::string_view raw);

/// The shortest text that reads back as `value` within 15 significant
/// digits (`%.15g`), independent of the C locale.
[[nodiscard]] std::string format_number(double value);

/// The "Binary input" test of one token: it has bytes of 0x80 and above
/// and is shorter than four times their count. The SPICE reader applies it
/// only to the first token of a card no reader rule recognises (R6-1 (A),
/// approved 2026-12-01, both netgen-compat modes; it replaces R6-11).
[[nodiscard]] bool looks_binary(std::string_view token) noexcept;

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
  /// The placeholder's port names, in its order.
  [[nodiscard]] const std::vector<std::string>& old_ports() const noexcept { return old_ports_; }

 private:
  CellId cell_;
  bool by_position_;
  std::vector<std::string> old_ports_;
  std::vector<std::pair<CellId, std::size_t>> instances_;
};

/// Empties a cell for a new definition (ports, nets, instances, properties
/// and the placeholder flag).
void clear_definition(Cell& cell);

/// Warnings of one file read by the Verilog, .sim and .ext readers, counted
/// as the SPICE reader counts them ("SPICE lexical structure"): the first
/// 100 are reported, the 101st is replaced by the cap message, and the read
/// ends with the `File <f> read with <n> warnings.` summary.
class WarningCounter {
 public:
  WarningCounter(const ReadOptions& options, std::string file) : options_(options), file_(std::move(file)) {}

  void warn(std::string_view code, std::string text, std::uint32_t line, const std::string* file = nullptr);
  void note(std::string_view code, std::string text, std::uint32_t line, const std::string* file = nullptr) const;
  /// The summary note when the read warned at least once.
  void summary() const;
  [[nodiscard]] diag::Diagnostic error(std::string_view code, std::string text, std::uint32_t line,
                                       const std::string* file = nullptr) const;
  [[nodiscard]] const std::string& file() const noexcept { return file_; }
  [[nodiscard]] std::uint32_t count() const noexcept { return count_; }

 private:
  const ReadOptions& options_;
  std::string file_;
  std::uint32_t count_ = 0;
};

/// The connections of an `ignore` entry (lvs-setup-file) for a call of
/// `class_name`: the note to print when the call is dropped, else nullopt.
/// `nets` are the call's connections (all one net: `shorted`).
[[nodiscard]] std::optional<std::string> ignored_call(const ReadOptions& options, std::string_view class_name,
                                                      const std::vector<NetId>& nets, bool case_insensitive);

/// Merges each pair of nets of `cell` into one net (Verilog `assign`,
/// `.ext` `equiv` and `merge`): a port's net survives, else the net created
/// first; ports and instance connections are renumbered and the merged
/// nets dropped.
void merge_nets(Cell& cell, const std::vector<std::pair<NetId, NetId>>& pairs);

/// The blank-separated words of one record line.
using Words = std::vector<std::string>;

/// Calls `record` for each non-blank line of `bytes` (the .sim and .ext
/// formats: one record per line, no continuation). A line longer than the
/// logical-line limit (LVS-READ-020) or a word longer than the name-length
/// limit (LVS-READ-021) stops the read; so does an error `record` returns.
[[nodiscard]] diag::Status for_each_record(const ReadOptions& options, const WarningCounter& warnings,
                                           std::string_view bytes,
                                           const std::function<diag::Status(const Words&, std::uint32_t)>& record);

/// A new cell in `file` with the given class and case sensitivity.
CellId add_cell(NetlistDb& db, std::string name, FileNumber file, DeviceClass device_class, bool case_insensitive);

}  // namespace hefesto::lvs::read

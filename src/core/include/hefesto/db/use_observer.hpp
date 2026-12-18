// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook H6 of openspec/changes/m10-digital-flow (design D3): observers of
// instance (use) renames and removals, and of a cell whose uses a `.mag`
// read has just settled. An area that keys parent-cell state by instance
// name (the digital area's HEFESTO_BLOCK_SUPPLY supply maps,
// digital-flow-mixed-signal "Supply hookup") registers one so that the
// state follows the instance in the same undo group as the edit:
//
//   renamed   db::rename_use, after the identifier changed and the change
//             recorder saw it (`identify`, undo/redo of a rename);
//   removed   db::remove_use, after the use is gone (`delete`, `erase *`,
//             `instance delete`, a cleared or removed cell, undo of a place);
//   read      cell::read_mag, after the read cell's identifiers are unique
//             (DBGenerateUniqueIds); an observer may answer an information
//             note, which the read reports.
//
// An observer runs with the database already changed and must not add or
// remove uses itself. With nothing registered every call is one atomic
// load, and no behaviour changes.
//
// Owner: MODEL (the list); each observer belongs to the area that registers
// it.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"

namespace hefesto::db {

class CellDef;

struct UseChange {
  enum class Kind { renamed, removed, read };
  Kind kind = Kind::renamed;
  CellDef* parent = nullptr;
  std::string_view old_id;  // renamed, removed
  std::string_view new_id;  // renamed
};

/// An observer: an information note to report (read only), else nullopt.
using UseObserver = std::function<std::optional<diag::Diagnostic>(const UseChange& change)>;

/// Registers `observer` under `key`, replacing an earlier one of that key
/// (registration is idempotent). Thread-safe.
void set_use_observer(std::string key, UseObserver observer);

/// Removes the observer of `key` (tests). Thread-safe.
void clear_use_observer(std::string_view key);

/// Calls every observer, in key byte order, and returns their notes.
std::vector<diag::Diagnostic> notify_use_change(const UseChange& change);

}  // namespace hefesto::db

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Consistency checks of a block's views (capability digital-flow-block-import
// "Name and geometry consistency checks"; design D6; Q-DIGITAL-6) and the GDS
// structure scan they and the subcell sharing rule use (Q-DIGITAL-16):
//   1. the LEF has a MACRO named like the block           (error, DIGITAL-BLOCK-005)
//   2. the GDS has a top structure named like the block   (error, DIGITAL-BLOCK-006)
//   3. DEF DESIGN, vh/nl/pnl module and spice/cdl top .subckt names (warning)
//   4. the GDS top bounding box within the LEF box, one manufacturing grid
//      of tolerance on each side                           (warning)
//   5. every LEF PIN in each netlist view's port list, compared in the
//      canonical name[i] form                              (warning)
// Warnings 3-5 carry DIGITAL-BLOCK-007 and list every mismatch.
//
// Owner: IMPORT.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/block/manifest/manifest.hpp"
#include "hefesto/digital/block/pins/pins.hpp"
#include "hefesto/digital/limits.hpp"

namespace hefesto::gds {
class ByteSource;
}

namespace hefesto::digital {

/// One GDS structure: its record range, hash and geometry summary.
struct GdsStructure {
  std::string name;
  std::uint64_t begin = 0;  // offset of BGNSTR
  std::uint64_t end = 0;    // offset just past ENDSTR
  std::string sha256;       // of the bytes [begin, end) (Q-DIGITAL-16)
  std::vector<std::string> children;  // SREF/AREF names, in order
  std::optional<PicoRect> own_box;    // boundaries, boxes and paths
  GdsLabels labels;
};

/// One SREF or AREF, in database units.
struct GdsRef {
  std::string parent;
  std::string child;
  bool reflect = false;    // STRANS bit 0 (reflection about the x axis, before rotation)
  int quarter_turns = 0;   // ANGLE / 90 (other angles are taken as 0)
  std::vector<std::int32_t> xy;
  std::int32_t cols = 1;   // AREF COLROW
  std::int32_t rows = 1;
};

/// The structure scan of one GDS stream.
struct GdsSummary {
  std::int64_t db_unit_pm = 1000;  // one database unit in picometres
  std::vector<GdsStructure> structures;
  std::vector<GdsRef> refs;

  [[nodiscard]] const GdsStructure* find(std::string_view name) const;
  /// True when no structure references `name`.
  [[nodiscard]] bool is_top(std::string_view name) const;
  /// The hierarchical bounding box of `name`; nullopt when empty.
  [[nodiscard]] std::optional<PicoRect> bbox(std::string_view name) const;
  /// `name` and every structure it references, depth first, each once.
  [[nodiscard]] std::vector<std::string> hierarchy(std::string_view name) const;
};

/// Scans a GDS stream (plain bytes; gzip already inflated by the source).
/// More than `max_references` SREF/AREF records stop the scan with
/// DIGITAL-BLOCK-018 (Q-DIGITAL-18).
[[nodiscard]] diag::Outcome<GdsSummary> scan_gds(gds::ByteSource& source,
                                                 std::size_t max_references = Limits{}.gds_references);

/// What the checks read.
struct CheckInputs {
  std::string name;
  const LefSummary* lef = nullptr;   // required
  const GdsSummary* gds = nullptr;   // nullptr: abstract-only (checks 2 and 4 skipped)
  std::map<std::string, std::string> texts;  // view id -> text of def, vh, nl, pnl, spice, cdl
  std::int64_t manufacturing_grid_nm = 0;
};

/// The findings in check order; a finding with `error` set stops the import.
[[nodiscard]] std::vector<CheckFinding> run_checks(const CheckInputs& inputs);
/// The DIGITAL-BLOCK diagnostics of `findings` (005/006 for errors of checks
/// 1 and 2, 007 for warnings).
[[nodiscard]] std::vector<diag::Diagnostic> check_diagnostics(const std::vector<CheckFinding>& findings);

/// The design name a netlist or DEF text declares (DEF DESIGN, the first
/// Verilog module, the first SPICE .subckt); nullopt when none.
[[nodiscard]] std::optional<std::string> declared_design(std::string_view view, std::string_view text);
/// The port names of the module/subcircuit `name` in a netlist text, in the
/// canonical name[i] form (Verilog buses expanded).
[[nodiscard]] std::vector<std::string> netlist_ports(std::string_view view, std::string_view text,
                                                    std::string_view name);

}  // namespace hefesto::digital

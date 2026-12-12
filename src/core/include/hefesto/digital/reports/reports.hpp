// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Sign-off report readers of a LibreLane run (capability
// digital-flow-results "Magic DRC report", "OpenROAD routing DRC report",
// "KLayout report databases", "Antenna report", "LVS report", "Results
// input limits", "Untrusted results and platform availability"; design
// D11; Q-DIGITAL-4, -18, -30). Every reader takes the file text (callers
// read at most the byte limit plus one byte, see read_report_file), never
// throws, and keeps what it parsed before a malformed line
// (DIGITAL-RESULT-001 with the line number) or a limit (DIGITAL-RESULT-018,
// `truncated`). Coordinates stay the decimal micron text of the report so
// mapping can convert them exactly (reports/mapping.hpp).
//
// The `.lyrdb` reader is the Q-DIGITAL-30 adapter: tapeout::signoff::
// read_lyrdb is still a stub on main, so the adapter carries the minimal
// XML reader the decision allows until it lands. lvs.netgen.json is read
// here too: the M9 lvs-reports module writes comp.json but publishes no
// reader yet (open item for M9).
//
// Owner: RESULTS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/results/limits.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::digital::reports {

using results::ResultLimits;

/// A point in microns as the report wrote it ("10.000", "5.1").
struct UmPoint {
  std::string x;
  std::string y;
  friend bool operator==(const UmPoint&, const UmPoint&) = default;
};

/// box: lower-left and upper-right; polygon: the hull points; edge: two
/// points; edge_pair: four points; none: located by net or pin, or not at all.
enum class Shape : std::uint8_t { none, box, polygon, edge, edge_pair };

struct Violation {
  std::string category;     // rule id (Magic `met1.2`), violation type, lyrdb category, "antenna", LVS kind
  std::string description;  // why-text, sources, text values
  std::string cell;
  std::string layer;
  Shape shape = Shape::none;
  std::vector<UmPoint> points;
  std::size_t multiplicity = 1;  // identical Magic boxes within one rule (Q-DIGITAL-4)
  std::string net;               // located by net name (antenna, LVS)
  std::string pin;               // `<instance>/<pin>` (antenna)
  // Antenna values (two decimals when shown).
  double partial = 0.0;
  double required = 0.0;
  double ratio = 0.0;

  friend bool operator==(const Violation&, const Violation&) = default;
};

enum class ReportKind : std::uint8_t { magic_drc, openroad_drc, klayout, antenna, lvs };

[[nodiscard]] std::string_view report_kind_name(ReportKind kind) noexcept;

/// One LVS pair of lvs.netgen.json (lvs-reports "JSON file").
struct LvsPair {
  std::string cell1;
  std::string cell2;
  std::int64_t nets1 = 0;
  std::int64_t nets2 = 0;
  std::vector<std::string> unmatched_nets;       // names from `badnets`, both circuits, in file order
  std::vector<std::string> unmatched_instances;  // names from `badelements`
  std::vector<std::string> pin_differences;      // pins listed in one circuit only
  friend bool operator==(const LvsPair&, const LvsPair&) = default;
};

struct Report {
  ReportKind kind = ReportKind::magic_drc;
  std::string cell;  // the checked cell (Magic DRC, lyrdb top)
  std::vector<Violation> violations;
  std::vector<std::string> categories;  // lyrdb category names (nested joined with '.')
  std::vector<LvsPair> lvs_pairs;
  bool truncated = false;
  std::vector<diag::Diagnostic> diagnostics;  // DIGITAL-RESULT-001 / -018
};

/// drc.magic.rpt (spec EBNF): one violation per box, `[INFO]` and empty
/// lines skipped anywhere, rule id from a trailing `(<layer>.<rule>)`,
/// identical boxes of one rule merged with a multiplicity.
[[nodiscard]] Report read_magic_drc(std::string_view text, const ResultLimits& limits = {});
/// OpenROAD detailed-routing `.drc`: three-line records; a record that
/// does not match stops parsing with its line number.
[[nodiscard]] Report read_openroad_drc(std::string_view text, const ResultLimits& limits = {});
/// antenna.rpt: field tracking, one violation per `VIOLATED` line, sorted by
/// decreasing partial ratio / required ratio (stable).
[[nodiscard]] Report read_antenna(std::string_view text, const ResultLimits& limits = {});
/// `.lyrdb` / `.xml` report database (Q-DIGITAL-30 adapter).
[[nodiscard]] Report read_klayout_report(std::string_view text, const ResultLimits& limits = {});
/// lvs.netgen.json: unmatched nets and devices per pair, as violations
/// located by name.
[[nodiscard]] Report read_lvs_report(std::string_view text, const ResultLimits& limits = {});

/// The kind of a report file by its name: `*.magic.rpt` / `drc.magic.rpt`,
/// `*.drc`, `antenna.rpt`, `*.lyrdb` / `*.xml`, `lvs.netgen.json`.
[[nodiscard]] std::optional<ReportKind> report_kind_of(const platform::Path& path);

/// The byte limit of a report kind.
[[nodiscard]] std::uint64_t byte_limit(ReportKind kind, const ResultLimits& limits) noexcept;

/// Reads a report file through `files` (at most its byte limit plus one
/// byte; never starts a process): a file above the limit is cut at its last
/// whole line and the report marked truncated (DIGITAL-RESULT-018). An
/// unreadable file is DIGITAL-RESULT-001.
[[nodiscard]] diag::Outcome<Report> read_report_file(platform::FileSystem& files, const platform::Path& path,
                                                     ReportKind kind, const ResultLimits& limits = {});

/// Two-decimal text of an antenna number ("3.00").
[[nodiscard]] std::string two_decimals(double value);

}  // namespace hefesto::digital::reports

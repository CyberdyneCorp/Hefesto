// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading one report file of a run (digital-flow-results "Results input
// limits", "Untrusted results and platform availability"): the kind by the
// file name, the byte limit (a line report above it is cut at its last
// whole line and marked truncated; a structured report is refused whole),
// and the dispatch to the readers. Only reads files; never starts a process.
//
// Owner: RESULTS.

#include <string>

#include "digital/reports/text_util.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/reports/reports.hpp"

namespace hefesto::digital::reports {

namespace {

bool line_format(ReportKind kind) noexcept {
  return kind == ReportKind::magic_drc || kind == ReportKind::openroad_drc || kind == ReportKind::antenna;
}

Report dispatch(ReportKind kind, std::string_view text, const ResultLimits& limits) {
  switch (kind) {
    case ReportKind::magic_drc:
      return read_magic_drc(text, limits);
    case ReportKind::openroad_drc:
      return read_openroad_drc(text, limits);
    case ReportKind::klayout:
      return read_klayout_report(text, limits);
    case ReportKind::antenna:
      return read_antenna(text, limits);
    case ReportKind::lvs:
      return read_lvs_report(text, limits);
  }
  return read_magic_drc(text, limits);
}

}  // namespace

std::optional<ReportKind> report_kind_of(const platform::Path& path) {
  const std::string name = path.filename().string();
  if (name.ends_with(".magic.rpt")) {
    return ReportKind::magic_drc;
  }
  if (name == "antenna.rpt") {
    return ReportKind::antenna;
  }
  if (name.ends_with(".drc")) {
    return ReportKind::openroad_drc;
  }
  if (name.ends_with(".lyrdb") || name.ends_with(".xml")) {
    return ReportKind::klayout;
  }
  if (name == "lvs.netgen.json") {
    return ReportKind::lvs;
  }
  return std::nullopt;
}

std::uint64_t byte_limit(ReportKind kind, const ResultLimits& limits) noexcept {
  switch (kind) {
    case ReportKind::magic_drc:
      return limits.magic_drc_bytes;
    case ReportKind::openroad_drc:
      return limits.openroad_drc_bytes;
    case ReportKind::klayout:
      return limits.lyrdb_bytes;
    case ReportKind::antenna:
      return limits.antenna_bytes;
    case ReportKind::lvs:
      return limits.netgen_json_bytes;
  }
  return limits.magic_drc_bytes;
}

diag::Outcome<Report> read_report_file(platform::FileSystem& files, const platform::Path& path, ReportKind kind,
                                       const ResultLimits& limits) {
  const std::uint64_t limit = byte_limit(kind, limits);
  auto text = files.read_at_most(path, static_cast<std::size_t>(limit + 1));
  if (!text.ok()) {
    return diag::make(codes::kMalformedReport,
                      path.generic_string() + " cannot be read (" + text.error().text + "); the report is unavailable.");
  }
  const std::string& data = text.value();
  if (data.size() <= limit) {
    return dispatch(kind, data, limits);
  }
  const std::string what = path.filename().string();
  if (!line_format(kind)) {
    Report report;
    report.kind = kind;
    report.truncated = true;
    report.diagnostics.push_back(detail::limit_reached(what, "bytes", limit));
    return report;
  }
  Report report = dispatch(kind, detail::whole_lines(std::string_view{data}.substr(0, limit)), limits);
  if (!report.truncated) {
    report.truncated = true;
    report.diagnostics.push_back(detail::limit_reached(what, "bytes", limit));
  }
  return report;
}

}  // namespace hefesto::digital::reports

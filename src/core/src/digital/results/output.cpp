// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run summary as JSON and text (hefesto-cli --flow-results [--json],
// `flow results`; digital-flow-results "Run summary", "Metric
// evaluation"). JSON keys are written in a fixed order, two-space
// indentation, one trailing LF; paths are relative to the run directory,
// so the output is byte-stable across hosts (design D17).
//
// Owner: RESULTS.

#include <nlohmann/json.hpp>

#include "hefesto/digital/results/summary.hpp"

namespace hefesto::digital::results {

namespace {

using OrderedJson = nlohmann::ordered_json;

OrderedJson optional_count(const std::optional<std::size_t>& n) {
  return n ? OrderedJson(*n) : OrderedJson(nullptr);
}

OrderedJson signoff_json(const GateTable& table) {
  OrderedJson rows = OrderedJson::array();
  for (const GateRow& r : table.rows) {
    OrderedJson row;
    row["metric"] = r.gate.metric;
    row["fails_when"] = r.gate.op == GateOp::greater ? ">" : "<";
    row["threshold"] = r.gate.threshold_text;
    row["state"] = gate_state_name(r.state);
    row["value"] = r.state == GateState::not_available ? OrderedJson(nullptr) : OrderedJson(r.value);
    rows.push_back(std::move(row));
  }
  return rows;
}

std::string relative_path(const platform::Path& path, const platform::Path& base) {
  return path.lexically_relative(base).generic_string();
}

}  // namespace

std::string results_json(const RunResults& run) {
  const RunSummary& s = run.summary;
  OrderedJson out;
  out["tag"] = s.tag;
  out["label"] = s.label;
  out["status"] = s.status;
  out["exit_status"] = s.exit_status ? OrderedJson(*s.exit_status) : OrderedJson(nullptr);
  out["started"] = s.started;
  out["ended"] = s.ended;
  out["duration"] = s.duration;
  out["design"] = s.design;
  out["flow"] = s.flow;
  out["librelane_version"] = s.librelane_version;
  out["version_source"] = s.version_source;
  out["pdk"] = s.pdk;
  out["scl"] = s.scl;
  out["pdk_commit"] = s.pdk_commit;
  out["has_record"] = s.has_record;
  out["has_final"] = s.has_final;
  out["warning_lines"] = optional_count(s.warning_lines);
  out["error_lines"] = optional_count(s.error_lines);
  out["metrics_source"] = run.metrics_source;
  out["metrics"] = run.metrics.items.size();
  out["signoff"] = signoff_json(run.gates);
  out["steps"] = run.steps.size();
  OrderedJson reports = OrderedJson::array();
  for (const ReportRef& r : run.reports) {
    reports.push_back(OrderedJson{{"kind", reports::report_kind_name(r.kind)}, {"step", r.step},
                                  {"path", relative_path(r.path, run.run_dir)}});
  }
  out["reports"] = std::move(reports);
  OrderedJson diagnostics = OrderedJson::array();
  for (const diag::Diagnostic& d : run.diagnostics) {
    diagnostics.push_back(
        OrderedJson{{"code", d.code}, {"severity", diag::severity_name(d.severity)}, {"text", d.text}});
  }
  out["diagnostics"] = std::move(diagnostics);
  return out.dump(2) + "\n";
}

std::string results_text(const RunResults& run) {
  const RunSummary& s = run.summary;
  std::string out;
  const auto line = [&out](std::string_view key, const std::string& value) {
    out += std::string{key} + ": " + value + "\n";
  };
  line("run", s.tag + (s.label.empty() ? "" : " (" + s.label + ")"));
  line("status", s.status);
  line("started", s.started);
  line("duration", s.duration);
  line("design", s.design);
  line("flow", s.flow);
  line("librelane", s.librelane_version);
  line("pdk", s.pdk + " / " + s.scl);
  line("warnings", s.warning_lines ? std::to_string(*s.warning_lines) : std::string{kUnknown});
  line("errors", s.error_lines ? std::to_string(*s.error_lines) : std::string{kUnknown});
  for (const GateRow& r : run.gates.rows) {
    out += "signoff " + r.gate.metric + " " + std::string{gate_state_name(r.state)} +
           (r.value.empty() ? "" : " (" + r.value + ")") + "\n";
  }
  return out;
}

}  // namespace hefesto::digital::results

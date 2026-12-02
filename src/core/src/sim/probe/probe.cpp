// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Probe resolution (design D4 "Two namings, one node"; simulation-ui-and-
// crossprobe "Probing a layout net", step 3): the net-name map's
// `layout_name` index first, then the entry whose point lies on the selected
// node. Names are never compared any other way. node_name is in
// node_name.cpp.
//
// M9 R5: probe_vectors and probe() (layout nets and device currents),
// trace_highlight and op_annotations over a completed job's vectors
// (probe.hpp "As landed (M9 R5)").
//
// Owner: SIMPROBE.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/schem/sim/crossprobe.hpp"
#include "hefesto/sim/probe/probe.hpp"
#include "sim/probe/sampling.hpp"

namespace hefesto::sim {

namespace {

namespace pd = probe_detail;

/// The first entry whose point satisfies `on_node`: net entries first, then
/// the rnode entries of `extresist` networks, each in map order.
const NetNameEntry* by_connectivity(const NetNameMap& map, const OnSelectedNode& on_node) {
  if (!on_node) {
    return nullptr;
  }
  for (const bool rnodes : {false, true}) {
    for (const NetNameEntry& entry : map.entries()) {
      if (entry.rnode.empty() != rnodes && on_node(entry.point)) {
        return &entry;
      }
    }
  }
  return nullptr;
}

diag::Diagnostic not_saved(const std::string& name) {
  return diag::make("SIM-PROBE-009", "Net " + name + " was not saved in this run");
}

/// "Probing a layout net", steps 3 and 4, with the job's map.
diag::Outcome<ProbeResult> probe_mapped_net(const NetNameMap& map, const pd::VectorIndex& index,
                                            const LayoutSelection& selection) {
  const auto on_node = selected_node_predicate(selection);
  auto entry = resolve_probe(map, selection, on_node.ok() ? on_node.value() : OnSelectedNode{});
  if (!entry.ok()) {
    return entry.error();
  }
  const Vector* v = index.find(entry.value().sim_name);
  if (v == nullptr) {
    return not_saved(entry.value().layout_name);
  }
  return ProbeResult{{v->name}, std::move(entry.value())};
}

/// "Probing a layout net", step 5: no map, the node name with `/` as `.`.
diag::Outcome<ProbeResult> probe_unmapped_net(const pd::VectorIndex& index, const LayoutSelection& selection) {
  auto name = node_name(selection);
  if (!name.ok()) {
    return name.error();
  }
  std::string key = name.value();
  std::replace(key.begin(), key.end(), '/', '.');
  const Vector* v = index.find(key);
  if (v == nullptr) {
    return not_saved(name.value());
  }
  return ProbeResult{{v->name}, std::nullopt};
}

diag::Outcome<ProbeResult> probe_layout_net(const Job& job, const std::vector<Vector>& vectors,
                                            const LayoutSelection& selection) {
  if (!job.dut.empty() && selection.root != nullptr && selection.root->name() != job.dut) {
    return diag::make("SIM-PROBE-008",
                      "Layout window shows " + selection.root->name() + ", but job simulated " + job.dut);
  }
  const pd::VectorIndex index(vectors);
  if (job.names != nullptr && !job.names->empty()) {
    return probe_mapped_net(*job.names, index, selection);
  }
  return probe_unmapped_net(index, selection);
}

/// True when `vector` (lower case) is a current vector of the device at
/// `path` (lower case, `.` separated): `@<path>[<param>]` for a top-level
/// device, `@<letter>.<path>[<param>]` inside subcircuits, or for a wrapper
/// subcircuit (`x...`) `@<c>.<path>.<primitive>[<param>]`.
bool is_device_vector(std::string_view vector, std::string_view path) {
  const std::size_t bracket = vector.find('[');
  if (vector.size() < 4 || vector.front() != '@' || vector.back() != ']' || bracket == std::string_view::npos) {
    return false;
  }
  if (path.find('.') == std::string_view::npos && vector.substr(1, bracket - 1) == path) {
    return true;  // ngspice names a top-level device's vectors without its letter
  }
  if (bracket < 3 || vector[2] != '.') {
    return false;
  }
  const std::string_view body = vector.substr(3, bracket - 3);
  const std::size_t last = path.rfind('.');
  const char first = path[last == std::string_view::npos ? 0 : last + 1];
  if (body == path) {
    return vector[1] == first;
  }
  return first == 'x' && body.size() > path.size() + 1 && body.starts_with(path) && body[path.size()] == '.' &&
         body.find('.', path.size() + 1) == std::string_view::npos;
}

/// "Probing device currents": the device's current vectors, below `xdut.`
/// first, then at the top level.
diag::Outcome<ProbeResult> probe_device(const std::vector<Vector>& vectors, const std::string& device) {
  std::string path = pd::lower(device);
  std::replace(path.begin(), path.end(), '/', '.');
  if (path.empty() || path.front() == '.' || path.back() == '.') {
    return diag::make("SIM-PROBE-010",
                      "No current saved for device " + device + "; enable \"save currents\" and run again");
  }
  for (const std::string& prefix : {std::string{"xdut."}, std::string{}}) {
    ProbeResult found;
    for (const Vector& v : vectors) {
      if (is_device_vector(pd::lower(v.name), prefix + path)) {
        found.vectors.push_back(v.name);
      }
    }
    if (!found.vectors.empty()) {
      return found;
    }
  }
  return diag::make("SIM-PROBE-010",
                    "No current saved for device " + device + "; enable \"save currents\" and run again");
}

std::string strip_voltage(std::string_view vector) {
  std::string name = pd::lower(vector);
  if (name.size() > 3 && name.starts_with("v(") && name.back() == ')') {
    name = name.substr(2, name.size() - 3);
  }
  return name;
}

}  // namespace

diag::Outcome<NetNameEntry> resolve_probe(const NetNameMap& map, const LayoutSelection& selection,
                                          const OnSelectedNode& on_selected_node) {
  const diag::Outcome<std::string> name = node_name(selection);
  if (name.ok()) {
    if (const NetNameEntry* entry = map.find_layout_name(name.value())) {
      return *entry;
    }
  }
  if (const NetNameEntry* entry = by_connectivity(map, on_selected_node)) {
    return *entry;
  }
  if (!name.ok()) {
    return name.error();
  }
  return diag::make("SIM-PROBE-001", "Net " + name.value() + " is not in the netlist of this run");
}

namespace {

// M9 R7 (task 16.2, schematic-simulation-integration "Waveform
// cross-probing"): `name` is the net's schem::vector_name.
diag::Outcome<ProbeResult> probe_schematic_net(const std::vector<Vector>& vectors, const std::string& name) {
  std::vector<std::string> names = schem::schematic_net_vectors(vectors, name);
  if (names.empty()) return diag::make("SIM-PROBE-009", "Net " + name + " was not saved in this run");
  return ProbeResult{std::move(names)};
}

}  // namespace

diag::Outcome<ProbeResult> probe_vectors(const Job& job, const ProbeTarget& target) {
  auto vectors = pd::completed_vectors(job);
  if (!vectors.ok()) {
    return vectors.error();
  }
  switch (target.kind) {
    case ProbeTarget::Kind::layout_net:
      return probe_layout_net(job, *vectors.value(), target.layout);
    case ProbeTarget::Kind::device_current:
      return probe_device(*vectors.value(), target.name);
    case ProbeTarget::Kind::schematic_net:
      return probe_schematic_net(*vectors.value(), target.name);
  }
  return diag::make("SIM-PROBE-009", "Net " + target.name + " was not saved in this run");
}

diag::Outcome<TraceId> probe(const Job& job, const ProbeTarget& target) {
  auto found = probe_vectors(job, target);
  if (!found.ok()) {
    return found.error();
  }
  const std::vector<Vector>& vectors = *job.vectors;
  const std::string& first = found.value().vectors.front();
  const auto it = std::find_if(vectors.begin(), vectors.end(), [&](const Vector& v) { return v.name == first; });
  return static_cast<TraceId>(it - vectors.begin());
}

diag::Outcome<NetHighlight> trace_highlight(const Job& job, std::string_view vector) {
  const diag::Diagnostic none = diag::make("SIM-PROBE-011", "No layout net for " + std::string{vector});
  if (job.names == nullptr) {
    return none;
  }
  const std::string node = strip_voltage(vector);
  const auto entries = job.names->entries();
  const auto named = std::find_if(entries.begin(), entries.end(),
                                  [&](const NetNameEntry& e) { return pd::lower(e.sim_name) == node; });
  if (node.empty() || node.front() == '@' || named == entries.end()) {
    return none;
  }
  NetHighlight out{job.dut, named->layout_name, {}};
  for (const bool rnodes : {false, true}) {
    for (const NetNameEntry& e : entries) {
      if (e.layout_name == out.layout_name && e.rnode.empty() != rnodes) {
        out.points.push_back(e.point);
      }
    }
  }
  return out;
}

diag::Outcome<std::vector<OpAnnotation>> op_annotations(const Job& job, double time) {
  auto map = pd::name_map(job);
  if (!map.ok()) {
    return map.error();
  }
  auto vectors = pd::completed_vectors(job);
  if (!vectors.ok()) {
    return vectors.error();
  }
  auto at = pd::locate(*vectors.value(), time);
  if (!at.ok()) {
    return at.error();
  }
  const pd::VectorIndex index(*vectors.value());
  std::vector<OpAnnotation> out;
  for (const NetNameEntry& entry : map.value()->entries()) {
    // One label per net (M9 R7: a killed net's on its first rnode).
    const Vector* v = pd::net_value_entry(*map.value(), entry) ? index.find(entry.sim_name) : nullptr;
    if (v != nullptr) {
      const double volts = pd::value_at(*v, at.value());
      out.push_back(OpAnnotation{entry.layout_name, entry.point, volts, format_op_voltage(volts)});
    }
  }
  return out;
}

std::string format_op_voltage(double volts) {
  if (!std::isfinite(volts)) {
    return std::string{std::isnan(volts) ? "nan" : volts > 0 ? "inf" : "-inf"} + "V";
  }
  if (volts == 0.0) {
    return "0.00V";
  }
  // Round to 3 significant digits first, so 0.9996 V reads 1.00V.
  const double magnitude = std::floor(std::log10(std::fabs(volts)));
  const double step = std::pow(10.0, magnitude - 2.0);
  const double rounded = std::round(volts / step) * step;
  static constexpr const char* kPrefixes[] = {"f", "p", "n", "u", "m", "", "k", "M", "G", "T"};
  int exponent = static_cast<int>(std::floor(std::log10(std::fabs(rounded)) / 3.0 + 1e-9)) * 3;
  exponent = std::clamp(exponent, -15, 12);
  const double mantissa = rounded / std::pow(10.0, exponent);
  const int digits = static_cast<int>(std::floor(std::log10(std::fabs(mantissa)) + 1e-9));
  const int decimals = std::clamp(2 - digits, 0, 20);
  char buffer[64];
  std::snprintf(buffer, sizeof buffer, "%.*f%sV", decimals, mantissa,
                kPrefixes[static_cast<std::size_t>((exponent + 15) / 3)]);
  return buffer;
}

}  // namespace hefesto::sim

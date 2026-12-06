// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for measurements (capability simulation-measurements-
// and-statistics "Measurement definitions", "Import of ngspice measure
// statements", "Measurement expressions"; openspec/changes/m9-lvs-simulation
// design D15, D20; task 15.4). The input is split at NUL bytes into:
//   1. an expression, parsed and evaluated with every name bound to 1.5;
//   2. deck text whose `.meas` lines and `.control` `meas` commands are
//      imported, then measured on a plot built from part 3;
//   3. bytes that become a scale and a vector (pairs of int16 samples).
// Checks: nothing crashes, hangs or recurses without bound (the expression
// limits SIM-MEAS-010), evaluation is deterministic, every imported
// measurement has a valid name, a measurement either has a finite value or
// a reason, and statistics of the values are finite where defined.
//
// Owner: SIMMEAS (M9 R10); tests/fuzz/ is shared (INTEGRATION).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/sim/meas/expr.hpp"
#include "hefesto/sim/meas/import.hpp"
#include "hefesto/sim/meas/meas.hpp"
#include "hefesto/sim/meas/stats.hpp"

namespace {

namespace sim = hefesto::sim;

std::vector<std::string_view> parts_of(std::string_view data) {
  std::vector<std::string_view> parts;
  std::size_t start = 0;
  while (parts.size() < 2) {
    const std::size_t nul = data.find('\0', start);
    if (nul == std::string_view::npos) {
      break;
    }
    parts.push_back(data.substr(start, nul - start));
    start = nul + 1;
  }
  parts.push_back(data.substr(start));
  while (parts.size() < 3) {
    parts.emplace_back();
  }
  return parts;
}

std::vector<std::string> lines_of(std::string_view text) {
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (start < text.size() && lines.size() < 4096) {
    std::size_t end = text.find('\n', start);
    end = end == std::string_view::npos ? text.size() : end;
    lines.emplace_back(text.substr(start, end - start));
    start = end + 1;
  }
  return lines;
}

sim::Plots plot_of(std::string_view bytes, bool ac) {
  sim::Vector scale{ac ? "frequency" : "time", ac ? "frequency" : "time", ac, {}, {}};
  sim::Vector y{"v(out)", "voltage", ac, {}, {}};
  double x = ac ? 1.0 : 0.0;
  for (std::size_t i = 0; i + 3 < bytes.size() && i < 4 * 4096; i += 4) {
    const auto dx = static_cast<double>(static_cast<std::uint8_t>(bytes[i]) % 16);
    x = ac ? x * (1.0 + dx / 8.0) : x + dx;  // ascending, with repeats
    const auto re = static_cast<double>(static_cast<std::int16_t>(static_cast<std::uint16_t>(
                        static_cast<std::uint8_t>(bytes[i + 1]) | (static_cast<std::uint8_t>(bytes[i + 2]) << 8)))) /
                    256.0;
    scale.real.push_back(x);
    y.real.push_back(re);
    if (ac) {
      scale.imag.push_back(0.0);
      y.imag.push_back(static_cast<double>(static_cast<std::int8_t>(bytes[i + 3])) / 16.0);
    }
  }
  return {sim::Plot{ac ? "ac1" : "tran1", {scale, y}}};
}

void check_values(const std::vector<sim::MeasValue>& values) {
  std::vector<std::optional<double>> column;
  for (const sim::MeasValue& v : values) {
    if ((v.value && !std::isfinite(*v.value)) || (!v.value && v.reason.empty())) {
      std::abort();
    }
    column.push_back(v.value);
  }
  const sim::Descriptive d = sim::describe(column);
  if (d.mean && std::isnan(*d.mean)) {
    std::abort();
  }
  (void)sim::histogram(column);
  (void)sim::spearman(column, column);
}

void fuzz_expression(std::string_view text) {
  auto e = sim::Expression::parse(text);
  if (!e.ok()) {
    return;
  }
  const auto resolve = [](const std::string&, std::string&) { return std::optional<double>{1.5}; };
  std::string r1;
  std::string r2;
  const auto a = e.value().evaluate(resolve, r1);
  const auto b = e.value().evaluate(resolve, r2);
  if (a.has_value() != b.has_value() || (a && *a != *b && !(std::isnan(*a) && std::isnan(*b))) || r1 != r2) {
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::string_view input{reinterpret_cast<const char*>(data), size};
  const auto parts = parts_of(input);
  fuzz_expression(parts[0]);

  const sim::MeasImport imported = sim::import_measure_statements(lines_of(parts[1]));
  for (const sim::Measurement& m : imported.measurements) {
    if (!sim::is_measurement_name(m.name) || !m.imported) {
      std::abort();
    }
  }
  if (!sim::check_measurements(imported.measurements, {"temp", "supply", "mc"}).ok()) {
    return 0;  // unknown names or cycles are refused before evaluation
  }
  for (const bool ac : {false, true}) {
    const sim::Plots plots = plot_of(parts[2], ac);
    const auto first = sim::evaluate_point(imported.measurements, plots);
    const auto again = sim::evaluate_point(imported.measurements, plots);
    for (std::size_t i = 0; i < first.size(); ++i) {
      if (first[i].value != again[i].value || first[i].reason != again[i].reason) {
        std::abort();
      }
    }
    check_values(first);
  }
  return 0;
}

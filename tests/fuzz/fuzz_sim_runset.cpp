// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for run-set point decks (capability simulation-sweeps
// "Point decks"; simulation-corners "Corner dimension";
// simulation-monte-carlo "Sample seeds", "User statistical parameters";
// openspec/changes/m9-lvs-simulation design D14, D20; round-3 open item).
// The input is split at its first NUL byte: the part before is a base deck
// (its `.param`, `.lib`, `.option`, `.temp`, source and `.control` lines are
// what point_deck() parses), the bytes after choose the point's changes
// (parameter, temperature, supply, source, sky130 corner, Monte Carlo mode,
// statistical parameter). Checks: point_deck() never crashes, is
// deterministic, keeps the title as the first line, adds a bounded number of
// lines, and two points that differ only in their job id differ only in the
// title line.
//
// Owner: SIMCMD (M9 R4; the library is SIMADV's); tests/fuzz/ is shared
// (INTEGRATION).

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/sim/runset/corners.hpp"
#include "hefesto/sim/runset/montecarlo.hpp"
#include "hefesto/sim/runset/point_deck.hpp"

namespace {

namespace sim = hefesto::sim;

std::vector<std::string> split_lines(std::string_view text) {
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t end = text.find('\n', start);
    lines.emplace_back(text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
    if (end == std::string_view::npos) {
      break;
    }
    start = end + 1;
  }
  return lines;
}

std::uint8_t byte_at(std::string_view bytes, std::size_t i) {
  return i < bytes.size() ? static_cast<std::uint8_t>(bytes[i]) : 0;
}

/// The point's changes chosen by `bytes` (missing bytes are zero).
sim::PointChanges changes_of(std::string_view bytes, const sim::CornerTable& table) {
  const std::uint8_t flags = byte_at(bytes, 0);
  const double level = static_cast<double>(byte_at(bytes, 1)) / 16.0 - 4.0;
  sim::PointChanges c;
  c.job_id = "rs-p000001";
  c.variables = table.variables;
  if ((flags & 1U) != 0) {
    c.params.emplace_back(byte_at(bytes, 2) % 2 == 0 ? "wn" : "WN", level);
  }
  if ((flags & 2U) != 0) {
    c.temperature = level * 40.0;
  }
  if ((flags & 4U) != 0) {
    c.supply = 0.9 + level / 40.0;
    c.supply_sources = {"Vdd", "vdd2"};
  }
  if ((flags & 8U) != 0) {
    c.sources.emplace_back("Vin", level);
  }
  if ((flags & 16U) != 0) {
    const auto& corner = table.corners[byte_at(bytes, 3) % table.corners.size()];
    auto app = sim::corner_application(table, sim::CornerLevel{corner.name, corner.name, 27.0, 1.0});
    if (app.ok()) {
      c.corner = app.value();
    }
  }
  if ((flags & 32U) != 0) {
    c.mode = static_cast<sim::McMode>(byte_at(bytes, 4) % 3);
    auto mc = sim::mc_application(table, c.mode, "tt");
    if (mc.ok()) {
      c.monte_carlo = mc.value();
    }
    c.nominal = (byte_at(bytes, 4) & 4U) != 0;
  }
  if ((flags & 64U) != 0) {
    sim::StatParameter p;
    p.name = "rsh";
    p.distribution = static_cast<sim::StatParameter::Distribution>(byte_at(bytes, 5) % 5);
    p.arguments = {1.0, 0.1, 3.0};
    p.mismatch = (byte_at(bytes, 5) & 8U) != 0;
    c.stat_parameters.push_back(p);
  }
  if ((flags & 128U) != 0) {
    c.dut_subckt = "inv";
  }
  return c;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::string_view input{reinterpret_cast<const char*>(data), size};  // NOLINT
  const std::size_t nul = input.find('\0');
  const std::vector<std::string> base = split_lines(input.substr(0, nul));
  const std::string_view bytes = nul == std::string_view::npos ? std::string_view{} : input.substr(nul + 1);
  static const auto table = sim::bundled_corner_table("sky130A");
  if (!table.ok()) {
    __builtin_trap();
  }
  sim::PointChanges changes = changes_of(bytes, table.value());
  std::vector<hefesto::diag::Diagnostic> warnings;
  const auto first = sim::point_deck(base, changes, warnings);
  (void)sim::after_last_model_line(base);
  std::vector<hefesto::diag::Diagnostic> seed_warnings;
  (void)sim::strip_seed_settings(base, seed_warnings);
  if (!first.ok()) {
    return 0;
  }
  const std::vector<std::string>& lines = first.value();
  // Each step adds at most a few lines (a `.param`, `.temp`, the Monte
  // Carlo and statistical lines, a title when the base has none).
  if (lines.size() > base.size() + 16 || lines.empty()) {
    __builtin_trap();
  }
  std::vector<hefesto::diag::Diagnostic> again_warnings;
  const auto again = sim::point_deck(base, changes, again_warnings);
  if (!again.ok() || again.value() != lines) {
    __builtin_trap();  // deterministic
  }
  changes.job_id = "rs-p000002";
  std::vector<hefesto::diag::Diagnostic> other_warnings;
  const auto other = sim::point_deck(base, changes, other_warnings);
  if (!other.ok() || other.value().size() != lines.size()) {
    __builtin_trap();
  }
  for (std::size_t i = 1; i < lines.size(); ++i) {
    if (other.value()[i] != lines[i]) {
      __builtin_trap();  // only the title names the job
    }
  }
  return 0;
}

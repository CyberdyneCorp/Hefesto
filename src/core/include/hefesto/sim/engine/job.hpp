// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A simulation job (openspec/changes/m9-lvs-simulation design.md D12,
// "Area contracts" SIMENG; capability simulation-analyses-and-results "Job
// lifecycle").
//
// Owner: SIMENG.

#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/sim/engine/engine.hpp"
#include "hefesto/sim/probe/net_name_map.hpp"

namespace hefesto::sim {

/// `<YYYYMMDD>-<HHMMSS>-<testbench>-<corner>[-<n>]`, or `<run set id>-p<index>`
/// for a point of a run set.
using JobId = std::string;

/// Added in the M9 R2 fix pass: a job id names a folder of the result store
/// (`<root>/<job id>/`), so it must be one safe path component: 1 to 255
/// bytes, not `.` or `..`, with no `/`, backslash, `:` or control character.
[[nodiscard]] inline bool is_safe_job_id(std::string_view id) noexcept {
  if (id.empty() || id.size() > 255 || id == "." || id == "..") {
    return false;
  }
  return std::none_of(id.begin(), id.end(), [](char c) {
    const auto u = static_cast<unsigned char>(c);
    return u < 0x20 || u == 0x7F || c == '/' || c == '\\' || c == ':';
  });
}

/// queued -> preparing -> loading -> running (<-> paused) -> one final state.
enum class JobState : std::uint8_t { queued, preparing, loading, running, paused, completed, failed, cancelled };

/// Added in M9 R5 (SIMPROBE): one resistor card of the DUT subcircuit
/// whose two nodes are entries of the job's net-name map (the `extresist`
/// network of parasitic mode `rc`), read from the deck at submit.
struct ResistorEdge {
  std::string name;   // the card's name, e.g. `R3`
  std::string node1;  // the nodes' spice names, in card order
  std::string node2;
  double ohms = 0.0;
  /// The segment's width in µm, from the card's `w=` (metres); nullopt
  /// when the deck does not give it.
  std::optional<double> width_um = std::nullopt;
  /// The layer thickness in µm; nullopt until the deck preparation supplies
  /// it from the technology.
  std::optional<double> thickness_um = std::nullopt;

  friend bool operator==(const ResistorEdge&, const ResistorEdge&) = default;
};

struct Job {
  JobId id;
  JobState state = JobState::queued;
  std::string dut;  // the DUT cell of a layout source; empty otherwise
  /// The DUT's net-name map; nullptr for a raw or imported deck.
  std::shared_ptr<const NetNameMap> names;
  /// Added in M9 R5 (SIMPROBE): the resistor edges of the DUT (see
  /// ResistorEdge); set at submit, nullptr or empty without a map.
  std::shared_ptr<const std::vector<ResistorEdge>> resistors = nullptr;
  /// Added in M9 R5 (SIMPROBE): an immutable copy of the final vectors of a
  /// completed job (the probes and the 3D feed read it, on any thread);
  /// nullptr until the job completes.
  std::shared_ptr<const std::vector<Vector>> vectors = nullptr;
};

}  // namespace hefesto::sim

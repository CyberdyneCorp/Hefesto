// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The ngspice raw format, CSV export and waveform measurements as pure
// functions (openspec/changes/m9-lvs-simulation design.md D12, D18;
// capability simulation-analyses-and-results "Final vector retrieval",
// "Raw file format", "CSV export", "Raw file import", "Waveform
// measurements"; Q-SIM-17). ResultStore (result_store.hpp) adds the files.
// Added in M9 R2 (task 13.3).
//
// Owner: SIMRES.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/sim/engine/engine.hpp"
#include "hefesto/sim/result/result_store.hpp"

namespace hefesto::sim {

/// Raw import cap (design D18, Q-SIM-25): 4 GiB, and never more than the
/// result budget once loaded.
inline constexpr std::uint64_t kMaxRawImportBytes = std::uint64_t{4} << 30;

/// The display name ngspice writes in raw files: `v(<node>)` for a voltage
/// vector named by its node, `i(<src>)` for `<src>#branch`, else the name.
[[nodiscard]] std::string display_name(const Vector& vector);

struct RawWriteOptions {
  bool binary = true;
  std::string title;    // the testbench title line without its leading `* `
  std::string date;     // C asctime layout without the newline; empty: now (local time)
  std::string command;  // `hefesto-<ver> ngspice-<ver>`; empty: no Command: line
};

/// The plots as one raw file, binary data little-endian (Q-SIM-17).
/// SIM-RESULT-004 when a plot is empty or its vectors differ in length.
[[nodiscard]] diag::Outcome<std::string> render_raw(const std::vector<Plot>& plots, const RawWriteOptions& options);

/// One plot named `name` with these vectors, rendered without copying them
/// into a Plot (same output as render_raw({Plot{name, vectors}}, options)).
[[nodiscard]] diag::Outcome<std::string> render_raw(std::string_view name, const std::vector<Vector>& vectors,
                                                    const RawWriteOptions& options);

/// SIM-RESULT-004 when render_raw(name, vectors, ...) would fail; nothing
/// is rendered.
[[nodiscard]] diag::Status check_raw_plot(std::string_view name, const std::vector<Vector>& vectors);

/// Added in M9 R10 (sim-bench): the same bytes as render_raw(name, vectors,
/// options), streamed into `sink` as the header and then pieces of at most
/// ~1 MiB of data from one reused buffer, so a large result (~40 MB for a
/// 1 000-node `tran`) is never built as one string. SIM-RESULT-004 as
/// render_raw (before any piece); SIM-RESULT-009 when the sink refuses one.
[[nodiscard]] diag::Status stream_raw(std::string_view name, const std::vector<Vector>& vectors,
                                      const RawWriteOptions& options, const platform::ChunkSink& sink);

/// Added for Q-SIM-40 (`result.raw` written while the run lasts): the first
/// bytes stream_raw() writes for a binary plot named `name` of `vectors`
/// with `points` points, up to and including the `Binary:` line. Only the
/// `No. Points:` line depends on `points`, and only its digit count on the
/// length of the header.
[[nodiscard]] std::string raw_binary_header(std::string_view name, std::span<const Vector> vectors,
                                            std::size_t points, const RawWriteOptions& options);

/// Added for Q-SIM-40: the binary data of points [first, last) of
/// `vectors`, the bytes stream_raw() writes for them (point-major, every
/// vector's value, complex ones as two values when any vector is complex),
/// streamed in pieces as stream_raw() streams them. Every vector holds at
/// least `last` points. False when the sink refused a piece.
[[nodiscard]] bool stream_raw_points(std::span<const Vector> vectors, std::size_t first, std::size_t last,
                                     const platform::ChunkSink& sink);

/// Parses a raw file of one or more plots, binary or ASCII. `name` prefixes
/// the diagnostics (`<name>:<line>: expected "No. Points:"`, `<name>: binary
/// data ends after point K of N`). A file whose data would take more than
/// `budget` bytes once loaded fails (SIM-RESULT-003) before anything is
/// allocated for it.
[[nodiscard]] diag::Outcome<std::vector<Plot>> parse_raw(std::string_view data, std::string_view name,
                                                         std::uint64_t budget = kDesktopResultBudget);

/// "CSV export": the plot's scale and `vectors` (empty: all), complex
/// vectors as re/im columns or, with `dbphase`, db/ph columns.
struct CsvOptions {
  bool dbphase = false;
  std::vector<std::string> vectors;  // names or display names; empty: every vector
};
[[nodiscard]] diag::Outcome<std::string> render_csv(const Plot& plot, const CsvOptions& options = {});

/// "Waveform measurements" (binary64). Arguments by function:
///   value_at x0 | min | max | avg [a b] | rms [a b] | cross level k dir |
///   delay level k dir level2 k2 dir2 (on `vector`, then on `target`, or
///   `vector` again) | risetime lo hi [lo_fraction hi_fraction];
/// dir is 1 rise, -1 fall, 0 either.
[[nodiscard]] diag::Outcome<double> measure(const Plot& plot, const WaveformMeasure& measure);

/// Added in the M9 R2 fix pass: `min` and `max` with the first x where the
/// extreme occurs (the spec table's "and the first x").
struct Extreme {
  double value = 0.0;
  double x = 0.0;
};
[[nodiscard]] diag::Outcome<Extreme> measure_extreme(const Plot& plot, const WaveformMeasure& measure);

}  // namespace hefesto::sim

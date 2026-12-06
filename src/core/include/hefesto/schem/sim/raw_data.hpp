// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The simulation results loaded for the `xschem` command (capability
// schematic-command, rows "xschem raw <what> ...", "xschem raw_clear",
// "xschem raw_read", "xschem simulate"; capability
// schematic-simulation-integration "Simulation launchers"): one plot read
// from a raw file (`xschem raw_read`) or from the stored result of a
// `schematic simulate` job (`xschem simulate`), and the `xschem raw` queries
// over it. Read-only use of sim/result (parse_raw, display_name).
//
// The result formats are Hefesto's (M9 R5, xschem clean room): the spec
// names the queries but not their output, and the xschem captures with
// results loaded (task 3.9) do not exist yet; the same in both modes of
// `xschem-compat` until the M8 spec team pins them (proposed row, raised to
// the user):
//   - a dataset is a run of points whose scale (the first vector) keeps the
//     direction of its first step; a reversal starts the next dataset (the
//     outer steps of a nested DC sweep). A plot of one point is one dataset;
//   - `raw loaded`: -1 with nothing loaded, else 0 (one set of results);
//   - `raw rawfile`, `raw sim_type`: the name the results were loaded from
//     and their analysis (`op`, `dc`, `tran`, `ac`, `noise`, `sp`, ...);
//     empty with nothing loaded;
//   - `raw vars`, `raw datasets`, `raw points [<dataset>]`: counts (0 with
//     nothing loaded); `points` without a dataset counts every point;
//   - `raw list`: the vector names; `raw index <name>`: the vector's index,
//     -1 when absent;
//   - `raw values <name> [<dataset>]`, `raw value <name> <point>
//     [<dataset>]`: real parts; `<point>` counts from the dataset's first
//     point (from the plot's first point without a dataset).
// A vector query with nothing loaded, an unknown vector, or a point or
// dataset out of range raises SCHEM-SIM-006; wrong arguments raise
// SCHEM-CMD-002. Names match the vector name or its display name,
// case-insensitively, a node voltage `v(<node>)` also by its node (`out`
// finds `v(out)` and the other way round).
//
// Added in M9 R5 (SCHEMSIM, task 16.1). Owner: SCHEMSIM.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/value.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/result/result_store.hpp"

namespace hefesto::schem {

/// The loaded results.
struct RawResults {
  std::string rawfile;                       // the name they were loaded from
  sim::Plot plot;
  std::vector<std::size_t> dataset_starts;   // the first point of each dataset
};

/// The analysis of `plot`: from its name (`tran1`, `Transient Analysis`,
/// `DC transfer characteristic`, ...), else from its scale vector (`time`
/// tran, `frequency` ac, one point op, otherwise dc).
[[nodiscard]] std::string raw_sim_type(const sim::Plot& plot);

/// The first point of each dataset of `plot` (see the file comment).
[[nodiscard]] std::vector<std::size_t> raw_dataset_starts(const sim::Plot& plot);

/// Added in M9 R7: the index of vector `name` in `plot`, matched as the
/// queries match names (the vector name or its display name,
/// case-insensitively, `v(<node>)` also by its node); nullopt when absent.
[[nodiscard]] std::optional<std::size_t> raw_vector_index(const sim::Plot& plot, std::string_view name);

/// `plot` as loaded results named `rawfile`.
[[nodiscard]] RawResults raw_results(std::string rawfile, sim::Plot plot);

/// `xschem raw_read <file> [<type>]`: the first plot of the raw file `path`
/// (with `type`, the first plot of that analysis). SCHEM-SIM-006 when the
/// file is larger than sim::kMaxRawImportBytes, cannot be read or parsed,
/// or holds no plot of `type`.
[[nodiscard]] diag::Outcome<RawResults> read_raw_results(platform::FileSystem& files, const platform::Path& path,
                                                         std::string_view type);

/// Added in M9 R7 ("Results interchange with xschem"): writes `loaded` as an
/// ngspice raw file (binary unless `ascii`) through sim::render_raw, its
/// vector names as loaded (the names of "Simulator vector names" for a
/// schematic job). SCHEM-SIM-006 when it cannot be rendered or written.
[[nodiscard]] diag::Status write_raw_results(platform::FileSystem& files, const platform::Path& path,
                                             const RawResults& loaded, bool ascii = false);

/// Added in M9 R7: the result formats of `xschem raw` per `xschem-compat`
/// mode (R5-4 (c) interim). Since M9 R10 (R7-GOLDEN-3, approved 2026-12-02)
/// `xschem-compat` ON copies the SCHEM-SIM-01/-08 captures (`xschem_texts`):
///   - one dataset per plot (a nested `dc` sweep is one dataset); a dataset
///     other than 0 (or -1, every point, for `values`) is out of range;
///   - with nothing loaded every query but `loaded` raises `No raw file
///     loaded`; an unknown query raises `Wrong command`;
///   - out of range: `points`, `values` give an empty result, `value` gives
///     `0`; an unknown vector gives an empty result for `value`, `values`;
///   - `value` prints 8 significant digits (`%.8g`), `values` each value as
///     `%.16g` followed by a space, as one string.
/// OFF keeps the interim formats of the file comment.
struct RawFormats {
  std::int64_t loaded = 0;       // `raw loaded` with results loaded
  std::int64_t not_loaded = -1;  // `raw loaded` with nothing loaded
  bool xschem_texts = false;     // M9 R10: the captures' formats (xschem-compat ON)

  friend bool operator==(const RawFormats&, const RawFormats&) = default;
};

/// M9 R10 (R7-GOLDEN-3): the console lines xschem prints on stderr when
/// results are loaded (`Raw file data read: <file>` and `points=<n>,
/// vars=<n>, datasets=<n> sim_type=<type>`, each ending in a newline) and
/// unloaded (`free_rawfile(): clearing data`), for `xschem-compat` ON.
[[nodiscard]] std::string raw_load_lines(const RawResults& loaded, const RawFormats& formats);
inline constexpr std::string_view kRawUnloadLine = "free_rawfile(): clearing data\n";

/// The formats of `xschem raw` for the session's `xschem-compat` setting.
[[nodiscard]] RawFormats raw_formats(bool xschem_compat);

/// `xschem raw <what> ...` (`args` starts with `<what>`) over `loaded`.
[[nodiscard]] diag::Outcome<cmd::Value> raw_query(const std::optional<RawResults>& loaded,
                                                  std::span<const std::string> args,
                                                  const RawFormats& formats = RawFormats{});

}  // namespace hefesto::schem

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waveform viewer's model (capability simulation-ui-and-crossprobe:
// "Waveform viewer layout", "Axes, units and complex display", "Cursors and
// readouts", "Waveform rendering performance", "Live waveforms during a
// run"; openspec/changes/m9-lvs-simulation design D23, tasks.md 17.2;
// DESIGN board docs/design/mockups/Waveforms.dc.html):
//
//   - WaveformViewer: one panel of traces sharing one x axis. A trace is one
//     vector of one plot of one job in one display mode; traces of a plot
//     whose scale differs in type from the panel's are refused (`Cannot mix
//     <type1> and <type2> scales in one viewer`). The legend names a trace
//     `<display name>` while one job is shown and `<display name>
//     [<corner>]` otherwise;
//   - cursors A and B: the value of each trace at each cursor by linear
//     interpolation in the displayed mode, ΔX, ΔY and 1/ΔX (Hz, when the x
//     unit is s);
//   - complex display: mag, db (default), phase (degrees in (-180, 180],
//     optional unwrap), re, im;
//   - decimate: when a trace has more samples than the panel has pixel
//     columns in its visible x range, each column holds the minimum and
//     maximum of its samples, so a one-sample glitch stays visible;
//   - LiveTraces: the streamed points of a running job, published at most
//     10 times per second, replaced by the stored vectors when the job ends.
//
// Added in M9 R11 (VIEWS, task 17.2): stacked panels (a trace's `panel`;
// add_panel, remove_panel, move_trace), the y axis mode (set_y_log), and
// placeholders of traces whose job or vector no longer exists (add_missing,
// legend `missing: <vector> [<job>]`, Requirement "Viewer state
// persistence"); the `sim view` and `sim cursor` commands drive them
// (waveform_commands.hpp).
//
// Toolkit-free and unit-tested (tests/unit/shell/waveform_model_test.cpp);
// the Raven card that draws it is waveform_panel.hpp.
//
// Owner: SHELL (M9 R10, task 17.2).

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/sim/engine/engine.hpp"
#include "hefesto/sim/engine/job_manager.hpp"

namespace hefesto::shell {

/// "Axes, units and complex display": how a complex vector is shown.
enum class ComplexMode : std::uint8_t { db, mag, phase, re, im };

[[nodiscard]] std::string_view complex_mode_name(ComplexMode mode) noexcept;
[[nodiscard]] std::optional<ComplexMode> complex_mode_from(std::string_view name) noexcept;

/// The axis unit of an ngspice vector type: `s` (time), `Hz` (frequency),
/// `V` (voltage), `A` (current), else empty.
[[nodiscard]] std::string_view unit_of(std::string_view vector_type) noexcept;

/// A value with an SI prefix from f to T and up to 4 significant digits,
/// then a space and `unit` when not empty: `10n s`, `100M Hz`, `1.2 V`,
/// `0` for zero. Prefix `u` is written `µ`.
[[nodiscard]] std::string si_label(double value, std::string_view unit = {});

/// One trace: a vector of one job's plot.
struct WaveformTrace {
  std::string job;     // the job id
  std::string corner;  // the job's corner label (legend with several jobs)
  std::string vector;  // the vector name in the plot
  std::string display;  // its display name (sim::display_name)
  std::string scale_type;  // the plot scale's vector type ("time", "frequency", ...)
  std::string type;        // the vector's type ("voltage", "current", ...)
  std::vector<double> x;
  std::vector<double> re;
  std::vector<double> im;  // empty unless complex
  ComplexMode mode = ComplexMode::db;
  bool unwrap = false;  // phase mode: unwrap the phase
  bool live = false;    // streamed points of a running job (dashed swatch)
  // Added in M9 R11 (VIEWS):
  std::size_t panel = 0;  // the stacked panel (0 = the top one)
  std::string plot;       // the plot name (`tran1`, `ac1`, ...), as views.json records it
  bool missing = false;   // a placeholder: its job or vector no longer exists (no samples)

  [[nodiscard]] bool complex() const noexcept { return !im.empty(); }
};

/// Added in M9 R11 (VIEWS): the plot name of a job's vectors, by its scale
/// vector's name as `sim` names them: `tran1` (`time`), `ac1` or `noise1`
/// (`frequency`), else `dc1` (a sweep) or `op1` (one point); empty for no
/// vectors.
[[nodiscard]] std::string plot_name_of(const std::vector<sim::Vector>& vectors);

/// The trace values in the trace's display mode (the real part of a real
/// vector; a complex vector by its mode).
[[nodiscard]] std::vector<double> displayed(const WaveformTrace& trace);

/// Linear interpolation of (x, y) at `at`; nullopt outside [x.front(),
/// x.back()] or for fewer than one sample.
[[nodiscard]] std::optional<double> interpolate(const std::vector<double>& x, const std::vector<double>& y,
                                                double at);

/// One pixel column of a decimated trace: the minimum and maximum of the
/// samples whose x falls in it (Requirement "Waveform rendering
/// performance"). Adjacent columns are joined by the renderer.
struct ColumnSpan {
  std::size_t column = 0;
  double lo = 0.0;
  double hi = 0.0;

  friend bool operator==(const ColumnSpan&, const ColumnSpan&) = default;
};

/// What to draw of a trace in [x0, x1] over `columns` pixel columns: the
/// samples themselves (`points`, as x, y pairs in data units) when there are
/// no more of them in the range than columns, else one ColumnSpan per
/// column that holds samples.
struct TraceDrawing {
  bool decimated = false;
  std::vector<std::pair<double, double>> points;
  std::vector<ColumnSpan> spans;
};

[[nodiscard]] TraceDrawing decimate(const std::vector<double>& x, const std::vector<double>& y, double x0, double x1,
                                    std::size_t columns);

/// One line of the cursor readout.
struct TraceReadout {
  std::string legend;
  std::optional<double> at_a;
  std::optional<double> at_b;
  std::optional<double> delta;  // at_b - at_a
};

struct CursorReadout {
  std::optional<double> a;
  std::optional<double> b;
  std::optional<double> delta_x;  // b - a
  std::optional<double> inverse;  // 1/ΔX in Hz, when the x unit is s
  std::string x_unit;
  std::vector<TraceReadout> traces;
  /// `ΔX = 10n s` and `1/ΔX = 100M Hz` (empty when not available).
  [[nodiscard]] std::string delta_text() const;
  [[nodiscard]] std::string inverse_text() const;
};

/// The x range of the panel.
struct XRange {
  double lo = 0.0;
  double hi = 1.0;
  bool log = false;
};

class WaveformViewer {
 public:
  /// What add() did: the trace's index, or why it was refused.
  struct Added {
    std::optional<std::size_t> index;
    std::string error;
  };
  /// Adds `vector` of `job`'s plot `vectors` (the scale is the first
  /// vector; matched as the vector name or its display name, ignoring
  /// case). Refused with `Cannot mix <type1> and <type2> scales in one
  /// viewer` when the plot's scale type differs from the panel's, and with
  /// `No vector <name> in job <job>` when it is not in the plot. A trace
  /// already shown (same job and vector) is replaced.
  Added add(const std::string& job, const std::string& corner, const std::vector<sim::Vector>& vectors,
            std::string_view vector);
  /// Removes trace `index` (ignored out of range).
  void remove(std::size_t index);
  void clear();

  /// Added in M9 R11 (VIEWS): stacked panels sharing the x axis; at least
  /// one. add_panel inserts an empty panel at `at` (0 .. panels()), moving
  /// the panels from there down; remove_panel removes panel `at` and its
  /// traces (refused for the last panel). false when refused or out of range.
  [[nodiscard]] std::size_t panels() const noexcept { return panels_; }
  bool add_panel(std::size_t at);
  bool remove_panel(std::size_t at);
  /// Moves trace `index` to `panel` (false out of range).
  bool move_trace(std::size_t index, std::size_t panel);
  /// The placeholder of a trace that cannot be restored: legend `missing:
  /// <vector> [<job>]`, no samples. Returns its index.
  std::size_t add_missing(const std::string& job, const std::string& plot, const std::string& vector,
                          std::size_t panel);
  /// The y axis mode (linear by default); values <= 0 are not drawn on a log axis.
  void set_y_log(bool log) noexcept { y_log_ = log; }
  [[nodiscard]] bool y_log() const noexcept { return y_log_; }

  [[nodiscard]] const std::vector<WaveformTrace>& traces() const noexcept { return traces_; }
  [[nodiscard]] std::size_t size() const noexcept { return traces_.size(); }
  /// The legend text of trace `index` (see the file comment).
  [[nodiscard]] std::string legend(std::size_t index) const;
  /// The panel's scale type ("time", ...) and its unit; empty while empty.
  [[nodiscard]] const std::string& scale_type() const noexcept { return scale_type_; }

  /// Sets the display mode of trace `index` (complex vectors only; false
  /// otherwise).
  bool set_mode(std::size_t index, ComplexMode mode, bool unwrap = false);

  /// Fit-all: the x range of every trace (log for a frequency scale whose
  /// samples are all positive, the default for `ac` and `noise` sweeps).
  void fit();
  [[nodiscard]] const XRange& range() const noexcept { return range_; }
  void set_range(XRange range) { range_ = range; }
  /// Zooms around `center` by `factor` (> 1 zooms in).
  void zoom(double center, double factor);

  void set_cursor_a(std::optional<double> x) { cursor_a_ = x; }
  void set_cursor_b(std::optional<double> x) { cursor_b_ = x; }
  [[nodiscard]] std::optional<double> cursor_a() const noexcept { return cursor_a_; }
  [[nodiscard]] std::optional<double> cursor_b() const noexcept { return cursor_b_; }
  [[nodiscard]] CursorReadout readout() const;

  /// The selected trace (cross-probe source), nullopt when none.
  void select(std::optional<std::size_t> index);
  [[nodiscard]] std::optional<std::size_t> selected() const noexcept { return selected_; }

  /// Replaces the points of every live trace of `job` with `vectors` (a
  /// running job's streamed points; the traces stay marked live), or with
  /// the stored final vectors (`final`: the live marking is removed).
  /// Returns the number of traces updated.
  std::size_t update_job(const std::string& job, const std::vector<sim::Vector>& vectors, bool final);

 private:
  [[nodiscard]] bool several_jobs() const;

  std::vector<WaveformTrace> traces_;
  std::size_t panels_ = 1;
  bool y_log_ = false;
  std::string scale_type_;
  XRange range_;
  std::optional<double> cursor_a_;
  std::optional<double> cursor_b_;
  std::optional<std::size_t> selected_;
};

/// The streamed points of one running job ("Live waveforms during a run"):
/// add() collects (vector, value) points as the engine's data callback
/// sends them (the scale vector first in each step); take() returns them as
/// vectors at most once per kLivePeriod, so the viewer updates at most 10
/// times per second.
///
/// Since M9 R11 the job manager keeps a running job's points itself
/// (sim::JobRecord::live, bounded by sim::kMaxLivePoints); the window reads
/// them through due(), the same 10-per-second throttle.
class LiveTraces {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::milliseconds kLivePeriod{100};

  /// Bounds what one job may stream into the viewer: points past this many
  /// per vector are dropped (crafted-input limit, R10-SHELL-2).
  static constexpr std::size_t kMaxLivePoints = 4'000'000;

  void add(std::string_view vector, double value);
  /// The vectors collected so far when kLivePeriod has passed since the
  /// last take (or on the first call); nullopt otherwise or when nothing
  /// new arrived.
  [[nodiscard]] std::optional<std::vector<sim::Vector>> take(Clock::time_point now);
  [[nodiscard]] std::size_t dropped() const noexcept { return dropped_; }

  /// Added in M9 R11: true when `live` (a running job's JobRecord::live)
  /// changed since the last true answer and kLivePeriod has passed since it
  /// (or on the first call): the viewer redraws the job's traces from
  /// `live.vectors`. reset() forgets the job (another job is shown).
  [[nodiscard]] bool due(const sim::LivePoints& live, Clock::time_point now);
  void reset();

 private:
  std::optional<std::uint64_t> serial_;  // of the LivePoints last answered
  std::vector<sim::Vector> vectors_;
  std::map<std::string, std::size_t, std::less<>> index_;
  std::optional<Clock::time_point> last_;
  bool fresh_ = false;
  std::size_t dropped_ = 0;
};

}  // namespace hefesto::shell

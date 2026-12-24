// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sim::RawStream: a job's `result.raw` written while its run lasts
// (Q-SIM-40; capability simulation-engine-embedding "Crash containment on
// desktop"). Added for the rc1000 overhead of `sim-bench`.
//
// While a transient runs, the worker sends a round of every vector at each
// progress report (Q-SIM-33) and the engine reports the points every
// vector holds (EngineCallbacks::on_points). The stream writes those
// points to `result.raw.part` next to `result.raw` as they come: the
// header first, sized for the number of points the run's progress
// projects, then the binary data, point after point. When the job is
// stored, complete() writes the points that came after the last report,
// writes the final header over the first one and renames the file into
// place, so the job's serial tail no longer renders and writes the whole
// result. When the guess was wrong (the final header has another length),
// or the vectors changed under it (a `vectors_reset`, a pause and resume,
// another set of vectors), the part file is removed and complete() answers
// false: the store then writes `result.raw` whole, as before. Either way
// the bytes are those of stream_raw() (raw.hpp), and readers never see a
// partial `result.raw` (the part file has another name).
//
// Thread safety: points() runs on the engine's reader thread, complete()
// and the destructor on any thread; one mutex orders them. A stream that
// was never completed removes its part file when it is destroyed.
//
// Owner: SIMRES.

#pragma once

#include <cstddef>
#include <functional>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/engine/engine.hpp"
#include "hefesto/sim/result/raw.hpp"

namespace hefesto::sim {

class RawStream {
 public:
  /// The plot name a set of vectors is stored under (the scale's analysis).
  using PlotNamer = std::function<std::string(std::span<const Vector>)>;

  /// Writes binary `path` (its parent made as needed) through `files`,
  /// which outlives the stream; `options.binary` is ignored.
  RawStream(platform::FileSystem& files, platform::Path path, RawWriteOptions options, PlotNamer name);
  ~RawStream();
  RawStream(const RawStream&) = delete;
  RawStream& operator=(const RawStream&) = delete;
  RawStream(RawStream&&) = delete;
  RawStream& operator=(RawStream&&) = delete;

  /// EngineCallbacks::on_points: every vector of `vectors` holds at least
  /// `points` points, `fraction` of the run is done (0 when unknown). The
  /// first call with a fraction in (0, 1) starts the file; `points` 0, or
  /// vectors other than the ones it started with, give it up.
  void points(std::span<const Vector> vectors, std::size_t points, double fraction);

  /// Completes `path` as stream_raw(name, vectors) would write it, from the
  /// streamed file. False when there is none or it does not fit; the part
  /// file is then removed and the caller writes the file whole. The
  /// vectors are checked (check_raw_plot) by the caller.
  [[nodiscard]] bool complete(std::string_view name, const std::vector<Vector>& vectors);

  /// The points written to the part file so far (0 before it starts and
  /// after it was given up).
  [[nodiscard]] std::size_t written() const;

 private:
  enum class State : std::uint8_t { idle, streaming, done };

  // Under mutex_.
  void start(std::span<const Vector> vectors, std::size_t points, double fraction);
  bool append(std::span<const Vector> vectors, std::size_t first, std::size_t last);
  [[nodiscard]] std::string shape(std::string_view name, std::span<const Vector> vectors) const;
  void give_up();

  platform::FileSystem& files_;
  platform::Path path_;
  platform::Path part_;
  RawWriteOptions options_;
  PlotNamer name_;

  mutable std::mutex mutex_;  // everything below
  State state_ = State::idle;
  std::size_t vectors_ = 0;        // vectors in the streamed plot
  std::size_t written_ = 0;        // points in the part file
  std::size_t header_bytes_ = 0;   // the length of the header written first
  std::string shape_;              // the header without its date and point count
};

}  // namespace hefesto::sim

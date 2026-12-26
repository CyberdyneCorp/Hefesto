// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SIMRES (Q-SIM-40). See raw_stream.hpp.

#include "hefesto/sim/result/raw_stream.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace hefesto::sim {

RawStream::RawStream(platform::FileSystem& files, platform::Path path, RawWriteOptions options, PlotNamer name)
    : files_(files), path_(std::move(path)), options_(std::move(options)), name_(std::move(name)) {
  part_ = path_;
  part_ += ".part";
  options_.binary = true;
}

RawStream::~RawStream() {
  const std::lock_guard lock{mutex_};
  give_up();
}

void RawStream::points(std::span<const Vector> vectors, std::size_t points, double fraction) {
  const std::lock_guard lock{mutex_};
  if (state_ == State::idle) {
    if (points > 0 && !vectors.empty() && fraction > 0.0 && fraction < 1.0) {
      start(vectors, points, fraction);
    }
    return;
  }
  if (state_ != State::streaming) {
    return;
  }
  if (points == 0 || points < written_ || vectors.size() != vectors_) {
    give_up();  // another set of vectors: complete() writes the file whole
    return;
  }
  if (points > written_ && !append(vectors, written_, points)) {
    give_up();
  }
}

bool RawStream::complete(std::string_view name, const std::vector<Vector>& vectors) {
  const std::lock_guard lock{mutex_};
  if (state_ != State::streaming || vectors.size() != vectors_ || vectors.empty()) {
    give_up();
    return false;
  }
  const std::size_t points = vectors.front().real.size();
  const std::string header = raw_binary_header(name, vectors, points, options_);
  // The guess held when the final header has the length of the first one;
  // the shape check catches another name, flag or variable list. A plot
  // with a vector of another length is padded (raw.hpp): written whole.
  const auto other_length = [points](const Vector& v) {
    return v.real.size() != points || (v.complex && v.imag.size() != points);
  };
  const bool fits = points >= written_ && header.size() == header_bytes_ && shape(name, vectors) == shape_ &&
                    std::none_of(vectors.begin(), vectors.end(), other_length);
  if (!fits || !append(vectors, written_, points) || !files_.write_at(part_, 0, header).ok() ||
      !files_.rename(part_, path_).ok()) {
    give_up();
    return false;
  }
  state_ = State::done;
  return true;
}

std::size_t RawStream::written() const {
  const std::lock_guard lock{mutex_};
  return written_;
}

void RawStream::start(std::span<const Vector> vectors, std::size_t points, double fraction) {
  // The header is written for the point count the run's progress projects;
  // only its digit count matters (raw_binary_header).
  const double projected = std::round(static_cast<double>(points) / fraction);
  const auto guess = std::max(points, static_cast<std::size_t>(projected));
  const std::string name = name_(vectors);
  const std::string header = raw_binary_header(name, vectors, guess, options_);
  const auto produce = [&](const platform::ChunkSink& sink) {
    return sink(header) && stream_raw_points(vectors, 0, points, sink);
  };
  if (!files_.create_directories(part_.parent_path()).ok() || !files_.write_atomic_stream(part_, produce).ok()) {
    give_up();
    return;
  }
  state_ = State::streaming;
  vectors_ = vectors.size();
  written_ = points;
  header_bytes_ = header.size();
  shape_ = shape(name, vectors);
}

bool RawStream::append(std::span<const Vector> vectors, std::size_t first, std::size_t last) {
  const platform::ChunkSink sink = [this](std::string_view piece) { return files_.append(part_, piece).ok(); };
  if (!stream_raw_points(vectors, first, last, sink)) {
    return false;
  }
  written_ = last;
  return true;
}

std::string RawStream::shape(std::string_view name, std::span<const Vector> vectors) const {
  RawWriteOptions fixed = options_;
  fixed.date = "-";
  return raw_binary_header(name, vectors, 0, fixed);
}

void RawStream::give_up() {
  if (state_ == State::streaming) {
    (void)files_.remove(part_);
  }
  state_ = State::done;
  written_ = 0;
}

}  // namespace hefesto::sim

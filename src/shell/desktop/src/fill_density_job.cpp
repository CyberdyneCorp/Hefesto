// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Fill & Density panel's long operation (see fill_density_job.hpp).
//
// Owner: SHELL (m13-tapeout-fill design.md D3).

#include "fill_density_job.hpp"

#include <algorithm>
#include <utility>

namespace hefesto::shell {

namespace {

const char* title_of(FillJobKind kind) {
  switch (kind) {
    case FillJobKind::density:
      return "Checking density";
    case FillJobKind::clear:
      return "Clearing fill";
    case FillJobKind::fill:
      break;
  }
  return "Generating fill";
}

}  // namespace

FillDensityJob::FillDensityJob(FillJobPorts ports) : ports_(std::move(ports)), state_(std::make_shared<State>()) {}

bool FillDensityJob::start(FillJobKind kind, const std::string& line,
                           std::function<void(const FillJobOutcome&)> finished) {
  if (state_->active || line.empty() || !ports_.post) {
    return false;
  }
  state_->active = true;
  state_->cancelled = false;
  state_->kind = kind;
  ports_.post(line, [state = std::weak_ptr<State>{state_}, finished = std::move(finished)](FillJobOutcome outcome) {
    const std::shared_ptr<State> alive = state.lock();
    if (alive == nullptr) {
      return;  // the panel was closed
    }
    alive->active = false;
    alive->last = std::move(outcome);
    if (finished) {
      finished(*alive->last);
    }
  });
  return true;
}

bool FillDensityJob::cancel() {
  if (!state_->active || state_->cancelled) {
    return false;
  }
  state_->cancelled = true;
  if (ports_.cancel) {
    ports_.cancel();
  }
  return true;
}

std::optional<FillJobCard> FillDensityJob::card() const {
  if (!state_->active) {
    return std::nullopt;
  }
  FillJobCard card;
  card.title = title_of(state_->kind);
  if (const std::optional<double> f = ports_.fraction ? ports_.fraction() : std::nullopt; f) {
    card.percent = static_cast<int>(std::clamp(*f, 0.0, 1.0) * 100.0);
  }
  card.cancel_enabled = !state_->cancelled;
  if (state_->cancelled) {
    card.note = state_->kind == FillJobKind::density ? "Stopping: no report is written"
                                                     : "Stopping: the previous fill is unchanged";
  }
  return card;
}

}  // namespace hefesto::shell

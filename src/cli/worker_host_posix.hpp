// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PosixWorkerHost: platform::WorkerHost for Linux and macOS, with
// posix_spawn and pipes and one reader thread per channel (capability
// hefesto-architecture "Long-lived worker processes"; openspec/changes/
// m9-lvs-simulation design D9 "Platform service", D10 "Worker IO").
//
// hefesto-cli and the desktop shell use it. The channel writes frames to the
// worker's standard input and reads frames from its standard output; the
// worker's standard error is inherited. SIGPIPE is ignored for the process,
// so a write to a worker that has exited fails instead of killing the host.
//
// Owner: PLATFORM.

#pragma once

#include <functional>
#include <memory>
#include <string>

#include "hefesto/platform/worker_host.hpp"

namespace hefesto::cli {

/// The path a worker spec's `program` is started from: a name with a `/` as
/// given; otherwise `<exe_dir>/<program>` when it exists, else
/// `<exe_dir>/../simd/<program>` when that exists (the build tree's layout,
/// m9-lvs-simulation task 14.1), else `<exe_dir>/<program>`. An empty
/// `exe_dir` leaves the name as given.
[[nodiscard]] std::string resolve_worker_program(const std::string& program, const std::string& exe_dir,
                                                 const std::function<bool(const std::string&)>& exists);

class PosixWorkerHost final : public platform::WorkerHost {
 public:
  /// Ignores SIGPIPE for the process.
  PosixWorkerHost();

  [[nodiscard]] bool supported() const noexcept override { return true; }
  [[nodiscard]] diag::Outcome<std::unique_ptr<platform::WorkerChannel>> start(
      const platform::WorkerSpec& spec) override;
};

}  // namespace hefesto::cli

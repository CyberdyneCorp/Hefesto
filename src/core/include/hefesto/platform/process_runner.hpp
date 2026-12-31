// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Optional external-process execution (capability hefesto-architecture,
// requirement "Platform services abstraction", scenario "No process
// execution"). The core declares the interface only; implementations that
// spawn processes live in the hosts (src/cli, desktop shell), never in core.

#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::platform {

struct ProcessRequest {
  std::string program;  // looked up on PATH when it has no '/'
  std::vector<std::string> args;
  std::optional<Path> working_directory;
  std::string stdin_data;
  // The three fields below serve runs over untrusted input (the read-only
  // git service, m10-diff-collab design D9); their defaults change nothing.
  /// The child's whole environment (it also decides the PATH `program` is
  /// looked up on); nullopt: the host's environment and PATH.
  std::optional<std::map<std::string, std::string>> environment = std::nullopt;
  /// The child and its process group are killed after this long; 0: never.
  std::chrono::milliseconds timeout{0};
  /// The child and its process group are killed once standard output and
  /// standard error together pass this many bytes; 0: no limit.
  std::uint64_t max_output_bytes = 0;
};

/// Why run() ended the process itself.
enum class ProcessStop : std::uint8_t { none, timeout, output_limit };

struct ProcessOutput {
  int exit_code = 0;  // 128 + signal number when the process was killed by a signal
  std::string stdout_data;
  std::string stderr_data;
  ProcessStop stopped = ProcessStop::none;  // the output is then incomplete
};

class ProcessRunner {
 public:
  ProcessRunner() = default;
  ProcessRunner(const ProcessRunner&) = delete;
  ProcessRunner& operator=(const ProcessRunner&) = delete;
  virtual ~ProcessRunner() = default;

  /// False on platforms without process execution (iPadOS).
  [[nodiscard]] virtual bool supported() const noexcept = 0;
  /// Runs to completion. PLATFORM-UNSUPPORTED-001 when !supported(),
  /// PLATFORM-PROCESS-001 when the process cannot be started.
  [[nodiscard]] virtual diag::Outcome<ProcessOutput> run(const ProcessRequest& request) = 0;
};

/// The core default: every request reports "unsupported".
class UnsupportedProcessRunner final : public ProcessRunner {
 public:
  [[nodiscard]] bool supported() const noexcept override { return false; }
  [[nodiscard]] diag::Outcome<ProcessOutput> run(const ProcessRequest& request) override;
};

}  // namespace hefesto::platform

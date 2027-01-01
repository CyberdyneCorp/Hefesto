// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Provider interfaces (capability tapeout-signoff-checklist "Results from
// other capabilities", "Density, fill and seal ring items", "LVS item";
// openspec/changes/m13-tapeout-signoff/design.md D6, Q-TAPEOUT-64). The
// density, fill, seal ring, LVS and EM/IR items obtain their results
// through these interfaces, which the providing capabilities implement and
// register in a ProviderRegistry (run/providers.hpp). Area contract
// published by the round-1 scaffold; register_builtin_providers answers
// CORE-NOTIMPL-011 until PROVIDERS (round 2) lands the LVS adapter and
// the fallbacks.
//
// Owner: PROVIDERS (scaffold stubs: SCAFFOLD).

#pragma once

#include <atomic>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/run/providers.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"

namespace hefesto::tapeout::signoff {

namespace structure {
struct StructureTable;  // structure/table.hpp (STRUCT)
}  // namespace structure
class SignoffSession;   // session/session.hpp (ENGINE)

/// What a provider reads.
struct ProviderInput {
  const RunRequest& request;
  const structure::StructureTable* records;  // from the structural pass; nullptr when unavailable
  SignoffSession* session;        // the read-back session; nullptr before ENGINE runs
  const std::atomic<bool>& cancel;
  platform::Path evidence_dir;    // signoff/<run-id>/<item-id>/
  const ItemSpec* spec = nullptr; // the item being evaluated
  std::string top;                // the run's top cell, empty if none
  platform::FileSystem* files = nullptr;  // the run's file system (evidence, result files)
  std::string input_sha256{};     // the run key's SHA-256 of the input file
};

/// What a provider returns: the item result, messages, markers, evidence
/// files (relative to the run folder) and the fingerprint of its inputs.
using ProviderOutcome = ItemOutcome;

class DensityProvider {
 public:
  virtual ~DensityProvider() = default;
  [[nodiscard]] virtual ProviderOutcome run(const ProviderInput& input) = 0;
};

class FillStatusProvider {
 public:
  virtual ~FillStatusProvider() = default;
  [[nodiscard]] virtual ProviderOutcome run(const ProviderInput& input) = 0;
};

class SealRingProvider {
 public:
  virtual ~SealRingProvider() = default;
  [[nodiscard]] virtual ProviderOutcome run(const ProviderInput& input) = 0;
};

class LvsProvider {
 public:
  virtual ~LvsProvider() = default;
  [[nodiscard]] virtual ProviderOutcome run(const ProviderInput& input) = 0;
};

class ReliabilityProvider {
 public:
  virtual ~ReliabilityProvider() = default;
  [[nodiscard]] virtual ProviderOutcome run(const ProviderInput& input) = 0;
};

/// Registers the providers built into the checklist (the LVS command
/// provider of D6).
[[nodiscard]] diag::Status register_builtin_providers(ProviderRegistry& registry);

}  // namespace hefesto::tapeout::signoff

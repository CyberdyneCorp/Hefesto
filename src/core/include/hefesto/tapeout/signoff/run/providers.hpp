// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The provider registry (capability tapeout-signoff-checklist "Results from
// other capabilities"; openspec/changes/m13-tapeout-signoff/design.md D4,
// D6, Q-TAPEOUT-64). The caller's RunContext owns one; the CLI and the
// desktop fill it at start-up, each parallel change adding its own
// registration function. The provider interfaces themselves are PROVIDERS'
// (providers/provider.hpp); this registry only holds them. An empty slot
// means the item falls back as Q-TAPEOUT-64 says.
//
// Owner: MODEL.

#pragma once

#include <memory>
#include <utility>

namespace hefesto::tapeout::signoff {

class DensityProvider;      // providers/provider.hpp
class FillStatusProvider;   // providers/provider.hpp
class SealRingProvider;     // providers/provider.hpp
class LvsProvider;          // providers/provider.hpp
class ReliabilityProvider;  // providers/provider.hpp

class ProviderRegistry {
 public:
  /// Each setter replaces the slot's provider (the last registration wins).
  void set_density(std::shared_ptr<DensityProvider> provider) noexcept { density_ = std::move(provider); }
  void set_fill_status(std::shared_ptr<FillStatusProvider> provider) noexcept { fill_ = std::move(provider); }
  void set_seal_ring(std::shared_ptr<SealRingProvider> provider) noexcept { seal_ring_ = std::move(provider); }
  void set_lvs(std::shared_ptr<LvsProvider> provider) noexcept { lvs_ = std::move(provider); }
  void set_reliability(std::shared_ptr<ReliabilityProvider> provider) noexcept { reliability_ = std::move(provider); }

  /// The registered provider, or nullptr (the fallback applies).
  [[nodiscard]] DensityProvider* density() const noexcept { return density_.get(); }
  [[nodiscard]] FillStatusProvider* fill_status() const noexcept { return fill_.get(); }
  [[nodiscard]] SealRingProvider* seal_ring() const noexcept { return seal_ring_.get(); }
  [[nodiscard]] LvsProvider* lvs() const noexcept { return lvs_.get(); }
  [[nodiscard]] ReliabilityProvider* reliability() const noexcept { return reliability_.get(); }

 private:
  std::shared_ptr<DensityProvider> density_;
  std::shared_ptr<FillStatusProvider> fill_;
  std::shared_ptr<SealRingProvider> seal_ring_;
  std::shared_ptr<LvsProvider> lvs_;
  std::shared_ptr<ReliabilityProvider> reliability_;
};

}  // namespace hefesto::tapeout::signoff

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Provider adapters over the parallel tapeout changes' public queries
// (capability tapeout-signoff-checklist "Density, fill and seal ring
// items", "Results from other capabilities"; openspec/changes/
// m13-tapeout-signoff/design.md D6, tasks.md 18.1, Q-TAPEOUT-42, -50,
// -64, -322, -323):
//
// - SealRingQueryProvider calls tapeout::sealring::place::find_seal_ring on
//   the sign-off session's read-back of the top cell (the recipe top cell
//   placed by the top, with its outer and inner rectangles). When the query
//   finds no ring, or no session is available, the item is decided by the
//   record-based recognition (structure::check_seal_ring_presence: recipe
//   and profile cells, the gf180mcu 167/5 marker anywhere below the top),
//   so a registered adapter never recognises less than the fallback.
// - DensityCheckProvider runs tapeout::fill::check with the PDK's default
//   density rule set on the read-back and writes the density reports of
//   Q-TAPEOUT-50 into the item's evidence folder. A check that cannot run
//   (no rule set, a layout under the window size, a cancel) makes the item
//   `not-run` with the reason.
//
// - FillStateProvider adds a known fill status to the record-based fill
//   presence. The digest of tapeout::fill::status() is a property of the
//   layout's top cell and is not in the stream, so only a host that wrote
//   the input from its session knows the status: the shuttle export
//   registers the provider; a run over a file keeps the record fallback
//   (freshness `warning`), unless `gds write` made that very file (same
//   SHA-256) in this session: WrittenFillProvider (Q-TAPEOUT-344).
//
// Owner: PROVIDERS (m13-tapeout-signoff round 3, INTEGRATION 18.1).

#pragma once

#include <memory>
#include <string>
#include <utility>

#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/cell/written.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"

namespace hefesto::tapeout::signoff {

class SealRingQueryProvider final : public SealRingProvider {
 public:
  [[nodiscard]] ProviderOutcome run(const ProviderInput& input) override;
};

class FillStateProvider final : public FillStatusProvider {
 public:
  /// `status` is that of the layout the input was written from; `none`
  /// leaves the record-based result as it is.
  explicit FillStateProvider(fill::FillStatus status) noexcept : status_(status) {}
  [[nodiscard]] ProviderOutcome run(const ProviderInput& input) override;

 private:
  fill::FillStatus status_;
};

class WrittenFillProvider final : public FillStatusProvider {
 public:
  explicit WrittenFillProvider(std::shared_ptr<const fill::WrittenLayouts> written) noexcept
      : written_(std::move(written)) {}
  [[nodiscard]] ProviderOutcome run(const ProviderInput& input) override;

 private:
  std::shared_ptr<const fill::WrittenLayouts> written_;
};

class DensityCheckProvider final : public DensityProvider {
 public:
  [[nodiscard]] ProviderOutcome run(const ProviderInput& input) override;
};

/// The density item of a density report: a message and the failing windows
/// (markers, in the input's database units) per failing rule; `pass` when
/// the report passes, else the spec's failure result (warning items warn).
[[nodiscard]] ItemOutcome density_item_outcome(const fill::DensityReport& report, const ItemSpec& spec,
                                               const std::string& top);

/// Registers the seal ring and density adapters (the slots they fill are
/// replaced). Called by the `signoff run` / `hefesto-cli --signoff` path.
void register_tapeout_providers(ProviderRegistry& registry);

}  // namespace hefesto::tapeout::signoff

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Provider-backed items, their fallbacks and the LVS command provider
// (capability tapeout-signoff-checklist "Density, fill and seal ring
// items", "LVS item", "Results from other capabilities"; design D6,
// Q-TAPEOUT-42, -64, -92).
//
// add_provider_evaluators registers `density`, `em-ir` and `lvs`, and
// wraps the structural `fill` and `seal-ring` evaluators: at evaluation
// time a provider registered in RunContext::providers answers; without one
//   - density and em-ir are `not-run`, "not available in this build"
//     (TAPEOUT-SIGNOFF-401);
//   - fill and seal-ring keep the record-based fallbacks of the structural
//     pass (fill presence, freshness `warning`; the seal ring recognition
//     rule of Q-TAPEOUT-42 with the profile's cell list and marker layer);
//   - lvs without a provider is `not-run` (401).
// A provider sees the structure table of the shared pass and, for LVS,
// the run's sign-off session.
//
// LvsCommandProvider (registered by register_builtin_providers): without
// a reference netlist the item is `not-applicable` when the profile does
// not require LVS and `not-run` naming the setting when it does
// (TAPEOUT-SIGNOFF-402, Q-TAPEOUT-92); otherwise it runs `lvs -layout
// <top> <netlist> <setup> <log> -json` in the session with the PDK's netgen
// setup file, reads the JSON file (`lvs-reports` "JSON file", 256 MiB cap,
// TAPEOUT-SIGNOFF-403/404) and passes only when every compared pair is a
// unique match (equal device and net counts, no bad nets, bad elements,
// property errors or unmatched pins).
//
// Owner: PROVIDERS.

#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"

namespace hefesto::tapeout::signoff {

namespace structure {
class StructurePass;
}  // namespace structure
class SessionCache;

/// The cap of a provider result file (Q-TAPEOUT-63).
inline constexpr std::size_t kMaxProviderFileBytes = std::size_t{256} << 20U;

/// One compared pair of an LVS JSON file.
struct LvsPairSummary {
  std::string layout_cell;
  std::string reference_cell;
  bool unique_match = false;
  std::vector<std::string> problems;  // why not, for the messages
};

/// Reads an `lvs -json` file (TAPEOUT-SIGNOFF-403 over the cap, -404 malformed).
[[nodiscard]] diag::Outcome<std::vector<LvsPairSummary>> read_lvs_json(std::string_view text,
                                                                       std::size_t max_bytes = kMaxProviderFileBytes);

/// The LVS item of `pairs` (pass only when every pair is a unique match).
[[nodiscard]] ProviderOutcome lvs_outcome(const std::vector<LvsPairSummary>& pairs, const ItemSpec& spec);

class LvsCommandProvider final : public LvsProvider {
 public:
  [[nodiscard]] ProviderOutcome run(const ProviderInput& input) override;
};

/// The netgen setup file of a request's PDK, relative to its variant directory.
[[nodiscard]] std::string netgen_setup_path(std::string_view variant);

void add_provider_evaluators(RunContext& context, std::shared_ptr<structure::StructurePass> pass,
                             std::shared_ptr<SessionCache> sessions);

}  // namespace hefesto::tapeout::signoff

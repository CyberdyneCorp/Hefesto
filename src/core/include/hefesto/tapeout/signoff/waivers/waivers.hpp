// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waiver store (capability tapeout-signoff-checklist "Waivers",
// "Waiver store"; openspec/changes/m13-tapeout-signoff/design.md D11,
// Q-TAPEOUT-56). Area contract published by the round-1 scaffold:
// WaiverEvaluation is the minimal type run/ reads for `ready`; the store
// functions answer CORE-NOTIMPL-011 until WAIVE (round 2) implements them.
//
// Owner: WAIVE (scaffold stubs: SCAFFOLD).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/model/types.hpp"

namespace hefesto::tapeout::signoff {

struct ChecklistProfile;  // profile/profile.hpp

/// One stored waiver.
struct Waiver {
  std::string id;  // first 16 hex digits of SHA-256(item|rule|geometry|created)
  std::string item;
  std::optional<std::string> rule;
  std::optional<Geometry> geometry;  // marker waiver: exact geometry
  std::string messages_sha256;       // item-level waiver: SHA-256 of the sorted messages
  std::string reason;
  std::string author;
  std::string created;  // UTC yyyy-mm-ddThh:mm:ssZ
  friend bool operator==(const Waiver&, const Waiver&) = default;
};

/// How the waivers apply to one run (WAIVE fills it in round 2). run/ reads
/// only `covered`: the ids of the items whose every failure is matched by a
/// non-lapsed waiver on a waivable item.
struct WaiverEvaluation {
  std::vector<std::string> covered;  // sorted
  std::vector<std::string> lapsed;   // waiver ids
  std::vector<std::string> refused;  // waiver ids on unwaivable items

  [[nodiscard]] bool covers(std::string_view item_id) const noexcept;
};

/// Limits of waivers.json (Q-TAPEOUT-63).
struct WaiverLimits {
  std::size_t max_bytes = std::size_t{16} << 20U;
  std::size_t max_entries = 100'000;
  std::size_t max_reason_bytes = 4096;
};

class WaiverStore {
 public:
  [[nodiscard]] static diag::Outcome<WaiverStore> load(gds::ByteSource& source, const WaiverLimits& limits = {});
  [[nodiscard]] diag::Status add(Waiver waiver);
  [[nodiscard]] diag::Status remove(std::string_view waiver_id);
  [[nodiscard]] diag::Status save(platform::FileSystem& files, const platform::Path& path) const;
  [[nodiscard]] const std::vector<Waiver>& waivers() const noexcept { return waivers_; }

 private:
  std::vector<Waiver> waivers_;
};

/// The waivers of `store` applied to `run` under `profile`.
[[nodiscard]] diag::Outcome<WaiverEvaluation> evaluate(const WaiverStore& store, const RunResult& run,
                                                       const ChecklistProfile& profile);

}  // namespace hefesto::tapeout::signoff

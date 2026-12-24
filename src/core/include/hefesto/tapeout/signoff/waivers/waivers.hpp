// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The waiver store (capability tapeout-signoff-checklist "Waivers",
// "Waiver store"; openspec/changes/m13-tapeout-signoff/design.md D11,
// Q-TAPEOUT-56).
//
// `signoff/waivers.json`: {"schema": 1, "waivers": [...]}, each entry
// {"id", "item", "rule"?, "marker"? (a geometry in database units),
// "messages_sha256"?, "reason", "author", "created"}, sorted by item, rule,
// geometry and id. The id is the first 16 hex digits of
// SHA-256(item|rule|geometry|created). Limits (Q-TAPEOUT-63): 16 MiB
// (TAPEOUT-SIGNOFF-501), 100 000 entries (-502), a non-empty reason of at
// most 4 096 bytes (-503); a malformed file is refused (-504).
//
// evaluate(): per item, a marker waiver is active when a marker of the
// same item and rule has exactly its geometry, an item-level waiver when
// the item's sorted messages still hash to its `messages_sha256`; any
// other waiver of the item has lapsed. Waivers of an item the profile marks
// not waivable are refused (inert). An item is covered when it failed or
// warned and an active item-level waiver applies, or every one of its
// markers (none unlisted) is matched by an active marker waiver.
//
// Owner: WAIVE.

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

/// How the waivers apply to one run. run/ reads only `covered`: the ids of
/// the items whose every failure is matched by a non-lapsed waiver on a
/// waivable item.
struct WaiverEvaluation {
  std::vector<std::string> covered;  // item ids, sorted
  std::vector<std::string> lapsed;   // waiver ids
  std::vector<std::string> refused;  // waiver ids on unwaivable items
  std::vector<std::string> active;   // waiver ids that match
  std::vector<std::string> lapsed_items;  // item ids with a lapsed waiver, in run order
  /// Per item (run order), its waivers and their state (round 3, task
  /// 12.2): what the reports list under each item, covered and lapsed alike.
  struct ItemState {
    std::string item;
    std::vector<std::string> active;  // waiver ids that match
    std::vector<std::string> lapsed;  // waiver ids that no longer match
    friend bool operator==(const ItemState&, const ItemState&) = default;
  };
  std::vector<ItemState> items;

  /// The waiver states of `item_id`, or nullptr when it has no waiver.
  [[nodiscard]] const ItemState* item_state(std::string_view item_id) const noexcept;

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
  [[nodiscard]] static diag::Outcome<WaiverStore> parse(std::string_view json, const WaiverLimits& limits = {});
  /// Adds `waiver` (its id computed when empty); the store stays sorted.
  [[nodiscard]] diag::Status add(Waiver waiver);
  [[nodiscard]] diag::Status remove(std::string_view waiver_id);
  [[nodiscard]] diag::Status save(platform::FileSystem& files, const platform::Path& path) const;
  [[nodiscard]] std::string to_json() const;
  [[nodiscard]] const std::vector<Waiver>& waivers() const noexcept { return waivers_; }
  [[nodiscard]] const Waiver* find(std::string_view waiver_id) const noexcept;

 private:
  std::vector<Waiver> waivers_;
  WaiverLimits limits_;
};

/// The stable id of `waiver` (ignores its `id`).
[[nodiscard]] std::string waiver_id(const Waiver& waiver);

/// SHA-256 of an item's sorted messages ("<code> <text>" lines).
[[nodiscard]] std::string messages_sha256(const std::vector<Message>& messages);

/// The waivers of `store` applied to `run` under `profile`.
[[nodiscard]] diag::Outcome<WaiverEvaluation> evaluate(const WaiverStore& store, const RunResult& run,
                                                       const ChecklistProfile& profile);

/// Why a new waiver for `item_id` is refused (TAPEOUT-SIGNOFF-505), or
/// nullopt when the profile lets it be waived.
[[nodiscard]] std::optional<diag::Diagnostic> refuse_waiver(const ChecklistProfile& profile, const RunResult& run,
                                                            std::string_view item_id);

}  // namespace hefesto::tapeout::signoff

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Helpers shared by the structural items: an ItemResult builder that
// derives the result from the messages it was given, and unit conversions
// for message texts and markers.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3, D5).

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/structure/table.hpp"

namespace hefesto::tapeout::signoff::structure {

/// TAPEOUT-SIGNOFF-103: the note that counts the messages or offenders an
/// item does not list.
inline constexpr std::string_view kUnlistedCode = "TAPEOUT-SIGNOFF-103";
/// A `not-applicable` item's reason.
inline constexpr std::string_view kNotApplicableCode = "TAPEOUT-SIGNOFF-108";
/// A `not-run` item's reason (no single top cell, no manufacturing grid).
inline constexpr std::string_view kTopNotRunCode = "TAPEOUT-SIGNOFF-109";
inline constexpr std::string_view kNoGridCode = "TAPEOUT-SIGNOFF-133";

/// Collects an item's messages: any error makes it `fail`, else any
/// warning `warning`, else the clean result (pass by default). At most
/// `max_listed` messages are kept; the rest still set the result and are
/// counted in one closing TAPEOUT-SIGNOFF-103 note, so the messages of an
/// item stay bounded like its offenders (Q-TAPEOUT-63, Q-TAPEOUT-95).
class ItemBuilder {
 public:
  explicit ItemBuilder(std::string_view id, std::size_t max_listed = std::numeric_limits<std::size_t>::max())
      : max_listed_(max_listed) {
    item_.id = std::string(id);
  }

  void error(std::string_view code, std::string text, std::optional<MessageLocation> at = std::nullopt) {
    failed_ = true;
    add(code, std::move(text), std::move(at));
  }
  void warn(std::string_view code, std::string text, std::optional<MessageLocation> at = std::nullopt) {
    warned_ = true;
    add(code, std::move(text), std::move(at));
  }
  void note(std::string_view code, std::string text, std::optional<MessageLocation> at = std::nullopt) {
    add(code, std::move(text), std::move(at));
  }
  /// A closing message past the cap (the offender count of offender_item).
  void summary(std::string_view code, std::string text) {
    item_.messages.push_back(Message{std::string(code), std::move(text), std::nullopt});
  }
  void marker(Marker m) { item_.markers.push_back(std::move(m)); }
  void unlisted(std::uint64_t count) { item_.unlisted_markers += count; }

  [[nodiscard]] ItemResult done(Result clean = Result::pass) && {
    if (unlisted_messages_ > 0) {
      summary(kUnlistedCode, std::to_string(unlisted_messages_) + " more messages not listed (" +
                                 std::to_string(item_.messages.size()) + " listed)");
    }
    item_.result = failed_ ? Result::fail : warned_ ? Result::warning : clean;
    return std::move(item_);
  }

 private:
  void add(std::string_view code, std::string text, std::optional<MessageLocation> at) {
    if (item_.messages.size() >= max_listed_) {
      ++unlisted_messages_;
      return;
    }
    item_.messages.push_back(Message{std::string(code), std::move(text), std::move(at)});
  }

  ItemResult item_;
  std::size_t max_listed_;
  std::uint64_t unlisted_messages_ = 0;
  bool failed_ = false;
  bool warned_ = false;
};

/// An item that does not apply, with its reason.
[[nodiscard]] inline ItemResult not_applicable(std::string_view id, std::string reason) {
  ItemResult r;
  r.id = std::string(id);
  r.result = Result::not_applicable;
  r.messages.push_back(Message{std::string(kNotApplicableCode), std::move(reason), std::nullopt});
  return r;
}

/// An item that was not run, with its code and reason.
[[nodiscard]] inline ItemResult not_run(std::string_view id, std::string_view code, std::string reason) {
  ItemResult r;
  r.id = std::string(id);
  r.result = Result::not_run;
  r.messages.push_back(Message{std::string(code), std::move(reason), std::nullopt});
  return r;
}

/// Database units of `table` in micrometres.
[[nodiscard]] inline double to_um(const StructureTable& table, std::int64_t v) {
  const double db = table.units.present && table.units.db > 0.0 ? table.units.db : 1e-9;
  return static_cast<double>(v) * db * 1e6;
}

/// The model's 32-bit layer pair (values past INT32_MAX clamp).
[[nodiscard]] inline signoff::LayerPair model_layer(LayerPair p) {
  constexpr std::uint64_t kMax = std::numeric_limits<std::int32_t>::max();
  return signoff::LayerPair{static_cast<std::int32_t>(std::min(p.layer, kMax)),
                            static_cast<std::int32_t>(std::min(p.type, kMax))};
}

[[nodiscard]] inline signoff::Point model_point(Point p) {
  return signoff::Point{p.x, p.y};
}

/// The name of the table's single top cell, or nullopt.
[[nodiscard]] inline std::optional<std::uint32_t> single_top(const StructureTable& table) {
  return table.tops.size() == 1 ? std::optional<std::uint32_t>{table.tops.front()} : std::nullopt;
}

}  // namespace hefesto::tapeout::signoff::structure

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
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "hefesto/tapeout/signoff/model/types.hpp"
#include "hefesto/tapeout/signoff/structure/table.hpp"

namespace hefesto::tapeout::signoff::structure {

/// Collects an item's messages: any error makes it `fail`, else any
/// warning `warning`, else the clean result (pass by default).
class ItemBuilder {
 public:
  explicit ItemBuilder(std::string_view id) { item_.id = std::string(id); }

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
  void marker(Marker m) { item_.markers.push_back(std::move(m)); }
  void unlisted(std::uint64_t count) { item_.unlisted_markers += count; }

  [[nodiscard]] ItemResult done(Result clean = Result::pass) && {
    item_.result = failed_ ? Result::fail : warned_ ? Result::warning : clean;
    return std::move(item_);
  }

 private:
  void add(std::string_view code, std::string text, std::optional<MessageLocation> at) {
    item_.messages.push_back(Message{std::string(code), std::move(text), std::move(at)});
  }

  ItemResult item_;
  bool failed_ = false;
  bool warned_ = false;
};

/// An item that does not apply, with its reason.
[[nodiscard]] inline ItemResult not_applicable(std::string_view id, std::string reason) {
  ItemResult r;
  r.id = std::string(id);
  r.result = Result::not_applicable;
  r.messages.push_back(Message{"", std::move(reason), std::nullopt});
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

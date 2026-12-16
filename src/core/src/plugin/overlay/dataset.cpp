// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// overlay::Dataset: reading and validating a plugin's dataset (see
// hefesto/plugin/overlay/dataset.hpp for the layout and the caps).
// Owner: OVERLAY (openspec/changes/m13-plugins design D20).

#include "hefesto/plugin/overlay/dataset.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

#include "hefesto/plugin/overlay/codes.hpp"
#include "hefesto/view3d/overlay/dataset.hpp"
#include "plugin/panel/value_reader.hpp"

namespace hefesto::plugin::overlay {

namespace {

using detail::ListView;
using detail::PropertyList;
using detail::refuse_limit;
using detail::refuse_malformed;
using detail::text_of;

constexpr detail::RefusalCodes kCodes{codes::kMalformed, codes::kLimit};
constexpr std::array<std::string_view, 4> kKindIds{"region-scalars", "markers", "edges", "net-scalars"};
constexpr std::array<std::string_view, 9> kKeys{"id",   "name",  "unit",  "kind", "range",
                                                "colour-map", "cell", "times", "items"};

std::string cap_text(std::size_t cap) {
  return std::to_string(cap);
}

/// The INT coordinates of a geometry list, as points.
std::vector<Point> points_of(const ListView& coords, const std::string& what) {
  std::vector<Point> out;
  out.reserve(coords.size() / 2);
  for (std::uint64_t k = 0; k + 1 < coords.size(); k += 2) {
    out.push_back(Point{detail::int_of(coords[k], what), detail::int_of(coords[k + 1], what)});
  }
  return out;
}

void check_rect(const std::vector<Point>& corners, const std::string& what) {
  if (corners[0].x > corners[1].x || corners[0].y > corners[1].y) {
    refuse_malformed(what + " is a rectangle with its corners swapped");
  }
}

class DatasetReader {
 public:
  Dataset read(const hf_value& value) {
    const PropertyList props{value, "dataset", kKeys};
    if (props.head() != "dataset") {
      refuse_malformed("dataset head must be `dataset`, not `" + props.head() + "`");
    }
    read_header(props);
    if (const hf_value* times = props.find("times")) {
      read_times(*times, props.key_name("times"));
    }
    read_items(props.require("items"), props.key_name("items"));
    return std::move(d_);
  }

 private:
  void read_header(const PropertyList& props) {
    d_.id = text_of(props.require("id"), props.key_name("id"), kMaxText);
    if (d_.id.empty()) {
      refuse_malformed("dataset key `id` is empty");
    }
    d_.name = text_of(props.require("name"), props.key_name("name"), kMaxText);
    d_.unit = text_of(props.require("unit"), props.key_name("unit"), kMaxText);
    const std::string kind = text_of(props.require("kind"), props.key_name("kind"), kMaxText);
    const auto parsed = parse_kind(kind);
    if (!parsed) {
      refuse_malformed("dataset kind `" + kind + "` is not region-scalars, markers, edges or net-scalars");
    }
    d_.kind = *parsed;
    read_range(props.require("range"), props.key_name("range"));
    d_.colour_map = text_of(props.require("colour-map"), props.key_name("colour-map"), kMaxText);
    const auto names = palette_names();
    if (std::find(names.begin(), names.end(), d_.colour_map) == names.end()) {
      refuse_malformed("dataset colour map `" + d_.colour_map + "` is not in the host palette set");
    }
    const hf_value* cell = props.find("cell");
    d_.cell = cell == nullptr ? std::string{} : text_of(*cell, props.key_name("cell"), kMaxText);
    if (d_.cell.empty() && d_.kind != Kind::net_scalars) {
      refuse_malformed("dataset has no `cell` (required for " + std::string{kind_id(d_.kind)} + ")");
    }
  }

  void read_range(const hf_value& raw, const std::string& what) {
    const ListView range{raw, what, 2};
    if (range.size() != 2) {
      refuse_malformed(what + " must be [MIN MAX]");
    }
    d_.min = detail::finite_of(range[0], what);
    d_.max = detail::finite_of(range[1], what);
    if (d_.min > d_.max) {
      refuse_malformed(what + " has MIN above MAX");
    }
  }

  void read_times(const hf_value& raw, const std::string& what) {
    const ListView times{raw, what, kMaxTimeSteps};
    if (times.size() == 0) {
      refuse_malformed(what + " is empty");
    }
    for (std::uint64_t k = 0; k < times.size(); ++k) {
      const double t = detail::finite_of(times[k], what);
      if (!d_.times.empty() && t <= d_.times.back()) {
        refuse_malformed(what + " is not strictly increasing");
      }
      d_.times.push_back(t);
    }
  }

  void read_items(const hf_value& raw, const std::string& what) {
    const ListView items{raw, what, kMaxPoints};
    const std::size_t steps = std::max<std::size_t>(1, d_.times.size());
    if (items.size() > kMaxSamples / steps) {
      refuse_limit("dataset has more than " + cap_text(kMaxSamples) + " samples (items times time steps)");
    }
    d_.items.reserve(items.size());
    for (std::uint64_t k = 0; k < items.size(); ++k) {
      d_.items.push_back(read_item(items[k]));
    }
  }

  Item read_item(const hf_value& raw) {
    const ListView pair{raw, "dataset item", 2};
    if (pair.size() != 2) {
      refuse_malformed("dataset item must be [GEOMETRY VALUE], [GEOMETRY LABEL] or [NET VALUE]");
    }
    Item item;
    if (d_.kind == Kind::net_scalars) {
      item.label = text_of(pair[0], "dataset net", kMaxText);
      take_points(1);
    } else {
      read_geometry(pair[0], item);
    }
    if (d_.kind == Kind::markers) {
      item.label = text_of(pair[1], "dataset marker label", kMaxText);
    } else {
      item.values = read_values(pair[1]);
    }
    return item;
  }

  void read_geometry(const hf_value& raw, Item& item) {
    const std::string what = "dataset " + std::string{kind_id(d_.kind)} + " geometry";
    const ListView coords{raw, what, UINT64_MAX};
    const std::uint64_t n = coords.size();
    if (d_.kind == Kind::region_scalars && n > 2 * kMaxPolygonVertices) {
      refuse_limit(what + " has more than " + cap_text(kMaxPolygonVertices) + " vertices");
    }
    if (!geometry_size_ok(n)) {
      refuse_malformed(what + " has " + std::to_string(n) + " coordinates");
    }
    take_points(n / 2);
    item.geometry = points_of(coords, what);
    item.rect = n == 4 && d_.kind != Kind::edges;
    if (item.rect) {
      check_rect(item.geometry, what);
    }
  }

  [[nodiscard]] bool geometry_size_ok(std::uint64_t n) const noexcept {
    switch (d_.kind) {
      case Kind::region_scalars:
        return n == 4 || (n >= 6 && n % 2 == 0);
      case Kind::markers:
        return n == 2 || n == 4;
      case Kind::edges:
        return n == 4;
      case Kind::net_scalars:
        return false;
    }
    return false;
  }

  std::vector<double> read_values(const hf_value& raw) {
    if (d_.times.empty()) {
      return {detail::number_of(raw, "dataset value")};
    }
    const ListView values{raw, "dataset values", d_.times.size()};
    if (values.size() != d_.times.size()) {
      refuse_malformed("dataset values must have one number per time step");
    }
    std::vector<double> out;
    out.reserve(values.size());
    for (std::uint64_t k = 0; k < values.size(); ++k) {
      out.push_back(detail::number_of(values[k], "dataset values"));
    }
    return out;
  }

  void take_points(std::uint64_t n) {
    if (n > kMaxPoints - points_) {
      refuse_limit("dataset has more than " + cap_text(kMaxPoints) + " points");
    }
    points_ += n;
  }

  Dataset d_;
  std::size_t points_ = 0;
};

}  // namespace

std::string_view kind_id(Kind kind) noexcept {
  return kKindIds.at(static_cast<std::size_t>(kind));
}

std::optional<Kind> parse_kind(std::string_view id) noexcept {
  const auto* it = std::find(kKindIds.begin(), kKindIds.end(), id);
  if (it == kKindIds.end()) {
    return std::nullopt;
  }
  return static_cast<Kind>(it - kKindIds.begin());
}

std::vector<std::string> palette_names() {
  return {view3d::overlay::heat_map().name, view3d::overlay::diverging_map().name};
}

hefesto::diag::Outcome<Dataset> read_dataset(const hf_value* value) {
  return detail::catch_refusal<Dataset>(kCodes,
                                        [value] { return DatasetReader{}.read(detail::read_value(value, "dataset")); });
}

}  // namespace hefesto::plugin::overlay

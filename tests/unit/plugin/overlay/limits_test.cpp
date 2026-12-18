// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The caps of an overlay dataset (Q-PLUGIN-16: 64 overlays per plugin;
// Q-PLUGIN-62: points, polygon vertices, time steps, samples, strings), each
// at and one past the cap, with magic-compat ON and OFF (capability
// plugin-api, Requirement "Plugin input limits"; m13-plugins task 15.1).
// Owner: OVERLAY.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>
#include <vector>

#include "abi/test_slot.hpp"
#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/overlay/codes.hpp"
#include "hefesto/plugin/overlay/store.hpp"
#include "panel/value_text.hpp"

namespace {

using hefesto::plugin::test::TestSlot;
using hefesto::plugin::test::ValueText;
namespace overlay = hefesto::plugin::overlay;
namespace codes = hefesto::plugin::overlay::codes;

#define LIMIT_TAGS "[cap:plugin-api][req:Plugin input limits]"

constexpr std::string_view kPlugin = "org.example.viafix";

/// Publishes the dataset built in `v` through a fresh slot; the status and
/// the last code.
std::pair<hf_status, std::string> publish(bool compat, const ValueText& v) {
  TestSlot slot{compat};
  slot->declare(hefesto::plugin::abi::ExtensionKind::overlay);
  overlay::Store store;
  const hf_status status = overlay::publish_from_value(store, *slot, v.root());
  const auto c = slot.codes();
  return {status, c.empty() ? std::string{} : c.back()};
}

/// [dataset id d name n unit u kind KIND range [0 1] colour-map heat cell top EXTRA... items ITEMS].
void dataset(ValueText& v, std::string_view kind, hf_value items, std::vector<hf_value> extra = {}) {
  std::vector<hf_value> all{v.str("dataset"), v.str("id"),    v.str("d"),          v.str("name"),
                            v.str("n"),       v.str("unit"),  v.str("u"),          v.str("kind"),
                            v.str(std::string{kind}), v.str("range"), v.list({ValueText::integer(0), ValueText::integer(1)}),
                            v.str("colour-map"), v.str("heat"), v.str("cell"),     v.str("top")};
  all.insert(all.end(), extra.begin(), extra.end());
  all.push_back(v.str("items"));
  all.push_back(items);
  v.set_root(v.list(std::move(all)));
}

/// A polygon of `n` vertices as a coordinate list.
hf_value polygon(ValueText& v, std::size_t n) {
  std::vector<hf_value> coords;
  for (std::size_t k = 0; k < n; ++k) {
    coords.push_back(ValueText::integer(static_cast<std::int64_t>(k)));
    coords.push_back(ValueText::integer(static_cast<std::int64_t>(k % 2)));
  }
  return v.list(std::move(coords));
}

void expect_limit(bool compat, const ValueText& v) {
  const auto [status, code] = publish(compat, v);
  CHECK(status == HF_E_LIMIT);
  CHECK(code == codes::kLimit);
}

}  // namespace

TEST_CASE("Overlay polygon of 4096 vertices; 4097 refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  ValueText at;
  dataset(at, "region-scalars", at.list({at.list({polygon(at, overlay::kMaxPolygonVertices), ValueText::real(1)})}));
  CHECK(publish(compat, at).first == HF_OK);
  ValueText past;
  dataset(past, "region-scalars",
          past.list({past.list({polygon(past, overlay::kMaxPolygonVertices + 1), ValueText::real(1)})}));
  expect_limit(compat, past);
}

TEST_CASE("Overlay dataset of 4194304 points; one more refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  const std::size_t polygons = overlay::kMaxPoints / overlay::kMaxPolygonVertices;
  ValueText v;
  const hf_value item = v.list({polygon(v, overlay::kMaxPolygonVertices), ValueText::real(1)});
  std::vector<hf_value> items(polygons, item);
  dataset(v, "region-scalars", v.list(items));
  CHECK(publish(compat, v).first == HF_OK);
  // One point more: the last polygon two vertices shorter plus a triangle.
  items.back() = v.list({polygon(v, overlay::kMaxPolygonVertices - 2), ValueText::real(1)});
  items.push_back(v.list({polygon(v, 3), ValueText::real(1)}));  // 4096 - 2 + 3 = one point past
  dataset(v, "region-scalars", v.list(items));
  expect_limit(compat, v);
}

TEST_CASE("Overlay time series of 1024 steps; 1025 refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  for (const std::size_t steps : {overlay::kMaxTimeSteps, overlay::kMaxTimeSteps + 1}) {
    ValueText v;
    std::vector<hf_value> times;
    for (std::size_t k = 0; k < steps; ++k) {
      times.push_back(ValueText::real(static_cast<double>(k)));
    }
    const hf_value values = v.list(std::vector<hf_value>(steps, ValueText::real(0.5)));
    dataset(v, "net-scalars", v.list({v.list({v.str("vdd"), values})}), {v.str("times"), v.list(times)});
    if (steps == overlay::kMaxTimeSteps) {
      CHECK(publish(compat, v).first == HF_OK);
    } else {
      expect_limit(compat, v);
    }
  }
}

TEST_CASE("Overlay samples: items times steps up to 16777216; one item more refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  const std::size_t steps = overlay::kMaxTimeSteps;
  const std::size_t items = overlay::kMaxSamples / steps;
  for (const std::size_t n : {items, items + 1}) {
    ValueText v;
    std::vector<hf_value> times;
    for (std::size_t k = 0; k < steps; ++k) {
      times.push_back(ValueText::real(static_cast<double>(k)));
    }
    const hf_value item =
        v.list({v.str("net"), v.list(std::vector<hf_value>(steps, ValueText::real(0.5)))});
    dataset(v, "net-scalars", v.list(std::vector<hf_value>(n, item)), {v.str("times"), v.list(times)});
    if (n == items) {
      CHECK(publish(compat, v).first == HF_OK);
    } else {
      expect_limit(compat, v);
    }
  }
}

TEST_CASE("Overlay strings of 4 KiB; 4097 bytes refused", LIMIT_TAGS) {
  const bool compat = GENERATE(true, false);
  for (const std::size_t n : {overlay::kMaxText, overlay::kMaxText + 1}) {
    ValueText v;
    dataset(v, "markers", v.list({v.list({v.list({ValueText::integer(0), ValueText::integer(0)}),
                                          v.str(std::string(n, 'L'))})}));
    if (n == overlay::kMaxText) {
      CHECK(publish(compat, v).first == HF_OK);
    } else {
      expect_limit(compat, v);
    }
  }
}

TEST_CASE("Overlays per plugin: 64 datasets; the 65th refused with PLUGIN-REG-004", LIMIT_TAGS) {
  TestSlot slot{GENERATE(true, false)};
  slot->declare(hefesto::plugin::abi::ExtensionKind::overlay);
  overlay::Store store;
  const auto publish_id = [&](const std::string& id) {
    auto v = ValueText::parse("[dataset id " + id +
                              " name n unit u kind net-scalars range [0 1] colour-map heat items []]");
    REQUIRE(v.has_value());
    return overlay::publish_from_value(store, *slot, v->root());
  };
  for (std::size_t k = 0; k < overlay::kMaxDatasetsPerPlugin; ++k) {
    REQUIRE(publish_id("d" + std::to_string(k)) == HF_OK);
  }
  CHECK(publish_id("extra") == HF_E_LIMIT);
  CHECK(slot.codes().back() == hefesto::plugin::codes::kRegLimit);
  CHECK(publish_id("d0") == HF_OK);  // replacing an id is not a new dataset
  CHECK(store.count(kPlugin) == overlay::kMaxDatasetsPerPlugin);
}

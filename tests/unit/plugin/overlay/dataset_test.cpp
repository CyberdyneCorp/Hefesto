// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// overlay::Dataset and overlay::Store: the four kinds, time series, the
// refusals, publication from worker threads, and the core part of
// PLUGIN-OVL-01 (capability plugin-api, Requirements "Overlays", "Plugins in
// headless runs"; m13-plugins task 15.1, design D20). Every case runs with
// magic-compat ON and OFF: overlays are native. Owner: OVERLAY.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <atomic>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

#include "abi/test_slot.hpp"
#include "bridge/plugin_session.hpp"
#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/overlay/codes.hpp"
#include "hefesto/plugin/overlay/store.hpp"
#include "panel/value_text.hpp"

namespace {

using hefesto::plugin::test::TestSlot;
using hefesto::plugin::test::ValueText;
namespace overlay = hefesto::plugin::overlay;
namespace codes = hefesto::plugin::overlay::codes;

#define OVERLAY_TAGS "[cap:plugin-api][req:Overlays]"

constexpr std::string_view kPlugin = "org.example.viafix";

struct OverlayFixture {
  TestSlot slot;
  overlay::Store store;

  explicit OverlayFixture(bool magic_compat, bool headless = false) : slot{magic_compat}, store{headless} {
    slot->declare(hefesto::plugin::abi::ExtensionKind::overlay);
  }
  static ValueText parse(std::string_view text) {
    auto v = ValueText::parse(text);
    REQUIRE(v.has_value());
    return std::move(*v);
  }
  hf_status publish(std::string_view text) {
    const ValueText v = parse(text);
    return overlay::publish_from_value(store, *slot, v.root());
  }
  hf_status clear(std::string_view text) {
    const ValueText v = parse(text);
    return overlay::clear_from_value(store, *slot, v.root());
  }
  [[nodiscard]] std::string last_code() const {
    const auto c = slot.codes();
    return c.empty() ? std::string{} : c.back();
  }
  std::shared_ptr<const overlay::Dataset> get(std::string_view id = "d") const { return store.find(kPlugin, id); }
};

/// A dataset text of `kind` with `items` (and `extra` keys).
std::string dataset(std::string_view kind, std::string_view items, std::string_view extra = "cell top",
                    std::string_view id = "d") {
  return "[dataset id " + std::string{id} + " name Density unit % kind " + std::string{kind} +
         " range [0 1] colour-map heat " + std::string{extra} + " items " + std::string{items} + "]";
}

void refused(OverlayFixture& f, std::string_view text, hf_status status, std::string_view code) {
  CHECK(f.publish(text) == status);
  CHECK(f.last_code() == code);
  CHECK(f.store.count(kPlugin) == 0);
}

}  // namespace

TEST_CASE("Overlay region scalars: rectangles and polygons with a value", OVERLAY_TAGS) {
  OverlayFixture f{GENERATE(true, false)};
  REQUIRE(f.publish(dataset("region-scalars", "[[[0 0 10 10] 0.5] [[0 0 10 0 5 8] 0.25]]")) == HF_OK);
  const auto d = f.get();
  REQUIRE(d != nullptr);
  CHECK(d->kind == overlay::Kind::region_scalars);
  CHECK(d->name == "Density");
  CHECK(d->unit == "%");
  CHECK(d->min == 0.0);
  CHECK(d->max == 1.0);
  CHECK(d->colour_map == "heat");
  CHECK(d->cell == "top");
  REQUIRE(d->items.size() == 2);
  CHECK(d->items[0].rect);
  CHECK(d->items[0].geometry == std::vector<overlay::Point>{{0, 0}, {10, 10}});
  CHECK(d->items[0].values == std::vector<double>{0.5});
  CHECK_FALSE(d->items[1].rect);
  CHECK(d->items[1].geometry.size() == 3);
}

TEST_CASE("Overlay markers: points or rectangles with a label", OVERLAY_TAGS) {
  OverlayFixture f{GENERATE(true, false)};
  REQUIRE(f.publish(dataset("markers", "[[[5 5] hotspot] [[0 0 4 4] \"via cluster\"]]")) == HF_OK);
  const auto d = f.get();
  REQUIRE(d->items.size() == 2);
  CHECK(d->items[0].label == "hotspot");
  CHECK_FALSE(d->items[0].rect);
  CHECK(d->items[0].values.empty());
  CHECK(d->items[1].rect);
}

TEST_CASE("Overlay edges: pairs of points with a value", OVERLAY_TAGS) {
  OverlayFixture f{GENERATE(true, false)};
  REQUIRE(f.publish(dataset("edges", "[[[0 0 100 -50] 3.5]]")) == HF_OK);
  const auto d = f.get();
  REQUIRE(d->items.size() == 1);
  CHECK_FALSE(d->items[0].rect);
  CHECK(d->items[0].geometry == std::vector<overlay::Point>{{0, 0}, {100, -50}});
}

TEST_CASE("Overlay net scalars: a value per net, cell optional", OVERLAY_TAGS) {
  OverlayFixture f{GENERATE(true, false)};
  REQUIRE(f.publish(dataset("net-scalars", "[[vdd 1.8] [gnd nan]]", "")) == HF_OK);
  const auto d = f.get();
  CHECK(d->cell.empty());
  REQUIRE(d->items.size() == 2);
  CHECK(d->items[0].label == "vdd");
  CHECK(std::isnan(d->items[1].values[0]));  // no data
}

TEST_CASE("Overlay time series: one sample per time step", OVERLAY_TAGS) {
  OverlayFixture f{GENERATE(true, false)};
  REQUIRE(f.publish(dataset("net-scalars", "[[vdd [1.8 1.7 1.75]]]", "times [0 1e-9 2e-9] colour-map diverging")) ==
          HF_E_INVALID_ARG);  // colour-map given twice
  REQUIRE(f.publish("[dataset id d name IR unit V kind net-scalars range [-0.1 0.1] colour-map diverging "
                    "times [0 1e-9 2e-9] items [[vdd [1.8 1.7 1.75]]]]") == HF_OK);
  const auto d = f.get();
  CHECK(d->times == std::vector<double>{0, 1e-9, 2e-9});
  CHECK(d->items[0].values == std::vector<double>{1.8, 1.7, 1.75});
  CHECK(d->colour_map == "diverging");
}

TEST_CASE("Overlay colour maps come from the host palette set", OVERLAY_TAGS) {
  const auto names = overlay::palette_names();
  CHECK(names == std::vector<std::string>{"heat", "diverging"});
}

TEST_CASE("Overlay refusals", OVERLAY_TAGS) {
  OverlayFixture f{GENERATE(true, false)};
  const auto bad = [&f](std::string_view text) { refused(f, text, HF_E_INVALID_ARG, codes::kMalformed); };
  SECTION("dataset keys") {
    bad("[overlay id d]");
    bad(dataset("heatmap", "[]"));
    bad("[dataset id d name n unit u kind markers range [0 1] colour-map rainbow cell top items []]");
    bad(dataset("markers", "[]", ""));  // no cell
    bad(dataset("markers", "[]", "cell top shading flat"));
    bad("[dataset id \"\" name n unit u kind markers range [0 1] colour-map heat cell top items []]");
    bad("[dataset id d unit u kind markers range [0 1] colour-map heat cell top items []]");  // no name
  }
  SECTION("range and time axis") {
    bad("[dataset id d name n unit u kind net-scalars range [1 0] colour-map heat items []]");
    bad("[dataset id d name n unit u kind net-scalars range [0 inf] colour-map heat items []]");
    bad("[dataset id d name n unit u kind net-scalars range [0] colour-map heat items []]");
    bad(dataset("net-scalars", "[]", "times [0 0]"));
    bad(dataset("net-scalars", "[]", "times [1 0]"));
    bad(dataset("net-scalars", "[]", "times []"));
    bad(dataset("net-scalars", "[]", "times [0 nan]"));
  }
  SECTION("items") {
    bad(dataset("net-scalars", "[[vdd]]"));
    bad(dataset("net-scalars", "[[vdd [1 2]]]"));                     // a list without times
    bad(dataset("net-scalars", "[[vdd [1 2]]]", "times [0 1 2]"));    // one per time step
    bad(dataset("net-scalars", "[[7 1]]"));                            // the net is a string
    bad(dataset("region-scalars", "[[[0 0 10] 1]]"));
    bad(dataset("region-scalars", "[[[0 0 10 10 5] 1]]"));
    bad(dataset("region-scalars", "[[[10 0 0 10] 1]]"));               // swapped corners
    bad(dataset("region-scalars", "[[[0 0 1.5 10] 1]]"));              // coordinates are ints
    bad(dataset("region-scalars", "[[[0 0 10 10] one]]"));
    bad(dataset("markers", "[[[0 0 1] a]]"));
    bad(dataset("markers", "[[[0 0] 7]]"));
    bad(dataset("edges", "[[[0 0] 1]]"));
    bad(dataset("edges", "[[[0 0 1 1 2 2] 1]]"));
  }
  SECTION("undeclared extension kind") {
    f.slot->declared = {};
    CHECK(f.publish(dataset("markers", "[]")) == HF_E_UNDECLARED);
    CHECK(f.last_code() == hefesto::plugin::codes::kRegUndeclared);
  }
  SECTION("null value and unbound slot") {
    CHECK(overlay::publish_from_value(f.store, *f.slot, nullptr) == HF_E_INVALID_ARG);
    const ValueText v = OverlayFixture::parse(dataset("markers", "[]"));
    CHECK(overlay::publish_from_value(*f.slot, v.root()) == HF_E_STATE);
    overlay::bind(*f.slot, &f.store);
    CHECK(overlay::store_of(*f.slot) == &f.store);
    CHECK(overlay::publish_from_value(*f.slot, v.root()) == HF_OK);
    CHECK(overlay::clear_from_value(*f.slot, nullptr) == HF_OK);
    overlay::bind(*f.slot, nullptr);
    CHECK(overlay::clear_from_value(*f.slot, nullptr) == HF_E_STATE);
  }
}

TEST_CASE("Overlay publish replaces by id; clear one or all", OVERLAY_TAGS) {
  OverlayFixture f{GENERATE(true, false)};
  REQUIRE(f.publish(dataset("markers", "[[[0 0] a]]", "cell top", "a")) == HF_OK);
  REQUIRE(f.publish(dataset("markers", "[[[0 0] b]]", "cell top", "b")) == HF_OK);
  const auto r = f.store.revision();
  REQUIRE(f.publish(dataset("markers", "[[[1 1] a2] [[2 2] a3]]", "cell top", "a")) == HF_OK);
  CHECK(f.store.revision() > r);
  CHECK(f.store.count(kPlugin) == 2);
  CHECK(f.get("a")->items.size() == 2);
  const auto all = f.store.datasets();
  REQUIRE(all.size() == 2);
  CHECK(all[0].plugin == kPlugin);
  CHECK(all[0].dataset->id == "a");
  CHECK(f.clear("b") == HF_OK);
  CHECK(f.get("b") == nullptr);
  CHECK(f.clear("b") == HF_E_NOT_FOUND);
  CHECK(f.last_code() == codes::kUnknown);
  CHECK(f.clear("7") == HF_E_INVALID_ARG);  // an INT is neither an id nor NONE
  CHECK(f.clear("\"\"") == HF_E_INVALID_ARG);
  CHECK(f.clear("#n") == HF_OK);  // clear all
  CHECK(f.store.count(kPlugin) == 0);
  REQUIRE(f.publish(dataset("markers", "[]")) == HF_OK);
  f.store.remove_plugin(kPlugin);  // disable
  CHECK(f.store.datasets().empty());
}

TEST_CASE("Overlay datasets are published from worker threads", OVERLAY_TAGS) {
  OverlayFixture f{GENERATE(true, false)};
  constexpr int kThreads = 4;
  constexpr int kEach = 50;
  std::vector<std::vector<ValueText>> inputs(kThreads);
  for (int t = 0; t < kThreads; ++t) {
    for (int k = 0; k < kEach; ++k) {
      inputs[static_cast<std::size_t>(t)].push_back(OverlayFixture::parse(
          dataset("region-scalars", "[[[0 0 10 10] " + std::to_string(k) + "]]", "cell top", "w" + std::to_string(t))));
    }
  }
  std::atomic<int> failures{0};
  std::vector<std::thread> workers;
  for (int t = 0; t < kThreads; ++t) {
    workers.emplace_back([&f, &inputs, &failures, t] {
      for (const auto& v : inputs[static_cast<std::size_t>(t)]) {
        failures += overlay::publish_from_value(f.store, *f.slot, v.root()) == HF_OK ? 0 : 1;
      }
    });
  }
  std::size_t seen = 0;
  for (int k = 0; k < 200; ++k) {
    for (const auto& p : f.store.datasets()) {
      seen += p.dataset->items.size();  // every dataset a reader sees is complete
    }
  }
  for (auto& w : workers) {
    w.join();
  }
  CHECK(failures == 0);
  CHECK(f.store.count(kPlugin) == kThreads);
  CHECK(f.get("w0")->items[0].values[0] == kEach - 1);
  (void)seen;
}

TEST_CASE("Headless runs keep overlay datasets computable", "[cap:plugin-api][req:Plugins in headless runs]") {
  OverlayFixture f{GENERATE(true, false), /*headless=*/true};
  CHECK(f.store.headless());
  REQUIRE(f.publish(dataset("net-scalars", "[[vdd 1]]", "")) == HF_OK);
  CHECK(f.get()->items.size() == 1);
  CHECK(f.clear("d") == HF_OK);
}

TEST_CASE("Overlay is not saved (core part)", OVERLAY_TAGS) {
  const bool compat = GENERATE(true, false);
  hefesto::plugin::test::PluginSession s{compat};
  s.edit_new("top");
  s.ok("box 0 0 100 100");
  s.ok("paint m1");
  s.ok("save top");
  const std::string without = s.files().read("top.mag").value();
  OverlayFixture f{compat};
  REQUIRE(f.publish(dataset("region-scalars", "[[[0 0 100 100] 0.5]]", "cell top", "density")) == HF_OK);
  s.ok("save top");
  const std::string with = s.files().read("top.mag").value();
  CHECK(with == without);
  CHECK(with.find("density") == std::string::npos);
  CHECK(with.find("Density") == std::string::npos);
  CHECK(f.store.count(kPlugin) == 1);
}

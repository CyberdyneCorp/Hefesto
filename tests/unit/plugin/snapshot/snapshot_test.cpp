// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Read-only snapshots and batched paint enumeration (capability
// plugin-api, requirements "Layout access", "Snapshot paint enumeration";
// Q-PLUGIN-28, design D16). Owner: IO (m13-plugins task 9.4).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <string>
#include <vector>

#include "bridge/plugin_session.hpp"
#include "hefesto/plugin/snapshot/snapshot.hpp"

namespace {

namespace snapshot = hefesto::plugin::snapshot;
namespace bridge = hefesto::plugin::bridge;
namespace db = hefesto::db;
using hefesto::plugin::test::PluginSession;
using hefesto::plugin::test::reply_ok;

std::uint32_t layer_of(const snapshot::Snapshot& snap, std::string_view name) {
  const snapshot::Layer* layer = snap.find_layer(name);
  REQUIRE(layer != nullptr);
  return layer->type;
}

/// Every rectangle of `layer` in `cell`, pulled `batch` at a time; the
/// batch sizes in `sizes`.
std::string pull(const snapshot::Snapshot& snap, std::uint32_t cell, std::uint32_t layer, std::uint32_t batch,
                 std::vector<std::uint32_t>* sizes = nullptr, std::optional<db::Rect> clip = std::nullopt) {
  auto it = snapshot::begin(snap, cell, layer, clip);
  REQUIRE(it);
  std::vector<db::Rect> buffer(batch);
  std::string out;
  for (;;) {
    const std::uint32_t n = it->next(batch, [&](std::uint32_t i, const db::Rect& r) { buffer[i] = r; });
    if (sizes != nullptr) {
      sizes->push_back(n);
    }
    if (n == 0) {
      break;
    }
    for (std::uint32_t i = 0; i < n; ++i) {
      const db::Rect& r = buffer[i];
      out += std::to_string(r.x0) + ' ' + std::to_string(r.y0) + ' ' + std::to_string(r.x1) + ' ' +
             std::to_string(r.y1) + ';';
    }
  }
  return out;
}

}  // namespace

TEST_CASE("Snapshot isolation", "[cap:plugin-api][req:Layout access]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  s.ok("box values 0i 0i 10i 10i; paint metal1");
  const snapshot::Snapshot held = snapshot::take(s.editor(), s.editor().cells.find("inv"));
  const std::string seen = pull(held, *held.data().root, layer_of(held, "metal1"), 8);
  CHECK(seen == "0 0 10 10;");
  s.ok("box values 100i 0i 110i 10i; paint metal1");  // the command thread edits on
  CHECK(pull(held, *held.data().root, layer_of(held, "metal1"), 8) == seen);
  const snapshot::Snapshot later = snapshot::take(s.editor(), s.editor().cells.find("inv"));
  CHECK(pull(later, *later.data().root, layer_of(later, "metal1"), 8) == "0 0 10 10;100 0 110 10;");
}

TEST_CASE("Batches cover the paint once", "[cap:plugin-api][req:Snapshot paint enumeration]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  for (int i = 0; i < 1000; ++i) {
    const int x = (i % 40) * 20;
    const int y = (i / 40) * 20;
    s.ok("box values " + std::to_string(x) + "i " + std::to_string(y) + "i " + std::to_string(x + 10) + "i " +
         std::to_string(y + 10) + "i; paint metal1");
  }
  const snapshot::Snapshot snap = snapshot::take(s.editor(), s.editor().cells.find("inv"));
  std::vector<std::uint32_t> sizes;
  const std::string pulled = pull(snap, *snap.data().root, layer_of(snap, "metal1"), 64, &sizes);
  REQUIRE(sizes.size() == 17);
  for (std::size_t i = 0; i < 15; ++i) {
    CHECK(sizes[i] == 64);
  }
  CHECK(sizes[15] == 40);
  CHECK(sizes[16] == 0);
  CHECK(pulled == s.paint("inv"));  // the plane's tiles in enumeration order
  // The same snapshot always gives the same sequence.
  CHECK(pull(snap, *snap.data().root, layer_of(snap, "metal1"), 7) == pulled);
}

TEST_CASE("Paint is clipped to the area and not flattened", "[cap:plugin-api][req:Snapshot paint enumeration]") {
  PluginSession s;
  s.edit_new("leaf");
  s.ok("box values 0i 0i 100i 100i; paint metal1; box values 0i 0i 10i 10i; paint metal2");
  s.edit_new("top");
  s.ok("box values 0i 0i 0i 0i; getcell leaf; box values 500i 500i 510i 510i; paint metal1");
  const snapshot::Snapshot snap = snapshot::take(s.editor(), s.editor().cells.find("top"));
  const std::uint32_t top = *snap.data().root;
  // Only the cell's own paint.
  CHECK(pull(snap, top, layer_of(snap, "metal1"), 4) == "500 500 510 510;");
  CHECK(pull(snap, top, layer_of(snap, "metal1"), 4, nullptr, db::Rect{505, 505, 600, 600}) == "505 505 510 510;");
  CHECK(pull(snap, top, layer_of(snap, "metal1"), 4, nullptr, db::Rect{510, 0, 600, 600}).empty());  // touching only
  // The child, its transform and its own paint.
  const snapshot::Cell* cell = snap.cell(top);
  REQUIRE(cell->children.size() == 1);
  const snapshot::Cell* leaf = snap.cell(cell->children[0].cell);
  REQUIRE(leaf != nullptr);
  CHECK(leaf->name == "leaf");
  CHECK(pull(snap, cell->children[0].cell, layer_of(snap, "m2"), 4) == "0 0 10 10;");
  CHECK_FALSE(snapshot::begin(snap, 99, layer_of(snap, "metal1")).has_value());
  CHECK_FALSE(snapshot::begin(snap, top, 9999).has_value());
}

TEST_CASE("Snapshot of labels, box, edit cell and selection", "[cap:plugin-api][req:Layout access]") {
  PluginSession s;
  s.edit_new("inv");
  s.ok("box values 0i 0i 10i 10i; paint metal1; label A; port make");
  s.ok("select area metal1");
  const snapshot::Snapshot snap = snapshot::take(s.editor(), s.editor().cells.find("inv"));
  const snapshot::Cell* cell = snap.cell(*snap.data().root);
  REQUIRE(cell->labels.size() == 1);
  CHECK(cell->labels[0].text == "A");
  CHECK(cell->labels[0].is_port());
  CHECK(snap.data().edit_cell == "inv");
  REQUIRE(snap.data().box);
  CHECK(*snap.data().box == db::Rect{0, 0, 10, 10});
  REQUIRE(snap.data().selection);
  CHECK(snap.cell(*snap.data().selection)->name == snapshot::kSelectionCell);
  CHECK(pull(snap, *snap.data().selection, layer_of(snap, "metal1"), 4) == "0 0 10 10;");
}

TEST_CASE("Namespaced property", "[cap:plugin-api][req:Layout access]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  s.add(bridge::CommandDesc{"viafix", "setpitch", "", "", true, {}},
        [&s](const bridge::ArgList&, hefesto::cmd::CommandContext&) {
          REQUIRE(bridge::run_command(s.session(), "property viafix:pitch 0.34").status == bridge::RunStatus::ok);
          return reply_ok();
        });
  s.ok("viafix::setpitch");
  const snapshot::Snapshot snap = snapshot::take(s.editor(), s.editor().cells.find("inv"));
  const auto* value = snap.cell(*snap.data().root)->properties.find("viafix:pitch");
  REQUIRE(value != nullptr);
  CHECK(hefesto::db::property_text(*value) == "0.34");
  s.ok("save inv");
  const std::string mag = s.files().read("inv.mag").value();
  CHECK(mag.find("string viafix:pitch 0.34") != std::string::npos);
}

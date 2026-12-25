// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// gds-write "Structure ordering": the cell-use index bins a cell whose uses
// span almost the whole int range. Regression of fuzz-nightly run
// 51047844726 (fuzz_def_reader, shard 0): bpBins.c's roundUp overflowed int
// ("signed integer overflow: 2000200164 - -200020012") when the bin count
// along an axis was computed for a bounding box about 2e9 units wide. The
// count is now computed in 64 bits; it equals Magic's for every box whose
// rounded-up width fits an int. Same in both magic-compat settings.
//
// Owner: HOUSEKEEPING (M9 R11, nightly fuzz finding).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/use_index.hpp"

namespace db = hefesto::db;
using hefesto::compat::CompatSettings;

namespace {

std::vector<db::Rect> wide_boxes() {
  // One use 1e9 wide (the bin size follows the widest use) and ten small
  // ones spread over [-1.05e9, 1.05e9]: roundUp(2.1e9, 1e9 + 1) > INT_MAX.
  std::vector<db::Rect> boxes{{-1050000000, 0, -50000000, 10}};
  for (int i = 0; i < 9; ++i) {
    const int x = -1000000000 + i * 250000000;
    boxes.push_back(db::Rect{x, 0, x + 10, 10});
  }
  boxes.push_back(db::Rect{1049999990, 0, 1050000000, 10});
  return boxes;
}

}  // namespace

TEST_CASE("Use index: a bounding box about 2e9 units wide bins without overflow, in both magic-compat settings",
          "[cap:gds-write][req:Structure ordering]") {
  for (const CompatSettings& compat : {CompatSettings{}, CompatSettings{false, true}}) {
    INFO("magic-compat " << compat.magic_compat);
    std::vector<std::unique_ptr<db::CellUse>> all;
    db::UseIndex index;
    for (const db::Rect& r : wide_boxes()) {
      auto u = std::make_unique<db::CellUse>();
      u->id = "u" + std::to_string(all.size());
      u->bbox = r;
      u->serial = all.size() + 1;
      index.place(*u);
      all.push_back(std::move(u));
    }
    std::vector<db::CellUse*> found;
    (void)index.search(db::Rect{-1000000000, 0, 1000000000, 10}, [&](db::CellUse& use) {
      found.push_back(&use);
      return true;
    });
    CHECK(index.state_for_test().binned);
    // The wide use and the eight small ones inside; the one at x = 1e9 only
    // touches the area's edge and the last lies outside it.
    CHECK(found.size() == 9);
    const std::vector<db::CellUse*> order = index.order(compat);
    REQUIRE(order.size() == all.size());
    CHECK(std::all_of(all.begin(), all.end(), [&](const std::unique_ptr<db::CellUse>& use) {
      return std::find(order.begin(), order.end(), use.get()) != order.end();
    }));
  }
}

namespace {

/// Free-standing uses 10 x 10 at given x, placed in `index` in order.
struct Row {
  std::vector<std::unique_ptr<db::CellUse>> all;
  db::UseIndex index;

  void add(int x) {
    auto u = std::make_unique<db::CellUse>();
    u->id = "u" + std::to_string(all.size());
    u->bbox = db::Rect{x, 0, x + 10, 10};
    u->serial = all.size() + 1;
    index.place(*u);
    all.push_back(std::move(u));
  }

  std::size_t count(const db::Rect& area) const {
    std::size_t n = 0;
    (void)index.search(area, [&](db::CellUse&) {
      ++n;
      return true;
    });
    return n;
  }
};

}  // namespace

// Re-run 51078255392 of the same input: bin corners past INT_MAX
// (bpEnum.h bpBinArea, "2000200160 + 200020016") and, for a cell spanning
// more than INT_MAX, its width, bin offsets and the doubled box of a second
// rebuild. They are held to the int range; every use is still found.
TEST_CASE("Use index: a cell spanning more than INT_MAX bins and rebuilds without overflow, in both magic-compat settings",
          "[cap:gds-write][req:Structure ordering]") {
  for (const CompatSettings& compat : {CompatSettings{}, CompatSettings{false, true}}) {
    INFO("magic-compat " << compat.magic_compat);
    Row row;
    const db::Rect everything{-2147483000, -1, 2147483000, 11};
    for (int i = 0; i < 10; ++i) {
      row.add(static_cast<int>(-2100000000LL + i * 466000000LL));  // int64: 5 * 466000000 > INT_MAX
    }
    (void)row.count(db::Rect{0, 0, 1, 1});  // a partial search bins the uses
    CHECK(row.index.state_for_test().binned);
    CHECK(row.count(everything) == 10);
    for (int i = 0; i < 10; ++i) {
      row.add(static_cast<int>(-2000000000LL + i * 444000000LL));
    }
    (void)row.count(db::Rect{0, 0, 1, 1});  // the second rebuild doubles the box
    CHECK(row.count(everything) == 20);
    CHECK(row.index.order(compat).size() == 20);
  }
}

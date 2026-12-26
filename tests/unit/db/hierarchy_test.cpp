// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cell namespace, instances, arrays, bounding boxes and flattening
// (layout-hierarchy).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "db_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/db/diag_codes.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/labels.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/db/use_index.hpp"
#include "hefesto/db/use_observer.hpp"
#include "hefesto/hints/hints.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/util/magic_hash_table.hpp"

namespace db = hefesto::db;
namespace tech = hefesto::tech;
using db::Rect;

namespace {

constexpr std::size_t kPlanes = 10;

db::CellDef* make(db::CellLibrary& lib, const char* name) {
  auto c = lib.create(name, kPlanes);
  REQUIRE(c.ok());
  return c.value();
}

db::CellUse* add_use(db::CellDef& parent, db::CellDef& child, db::PlaceOptions o = {}) {
  auto u = db::place(parent, child, o);
  REQUIRE(u.ok());
  return u.value();
}

db::Label label(const char* text, Rect r, bool port = false) {
  db::Label l;
  l.text = text;
  l.rect = r;
  l.port_directions = port ? db::kPortNorth : 0;
  return l;
}

std::vector<std::string> label_texts(const db::CellDef& d) {
  std::vector<std::string> out;
  for (const auto& l : d.labels()) {
    out.push_back(l.text);
  }
  return out;
}

}  // namespace

#define HI "[cap:layout-hierarchy]"

TEST_CASE(".mag suffix is stripped and new cells are empty", HI "[req:Cell definitions and the cell namespace]") {
  db::CellLibrary lib;
  auto* inv = make(lib, "inv.mag");
  CHECK(inv->name() == "inv");
  CHECK(lib.find("inv") == inv);
  CHECK(inv->bbox() == Rect{0, 0, 1, 1});
  CHECK(inv->extended_bbox() == Rect{0, 0, 1, 1});
  CHECK(inv->flags() == db::CellFlags{});
  CHECK(make(lib, "")->name() == "(UNNAMED)");
  const auto dup = lib.create("inv", kPlanes);
  REQUIRE_FALSE(dup.ok());
  CHECK(dup.error().code == db::codes::kCellExists);
}

TEST_CASE("the cell namespace iterates in Magic's hash order", HI "[req:Cell definitions and the cell namespace]") {
  db::CellLibrary lib;
  hefesto::util::MagicHashTable<int> reference(64);
  for (const char* n : {"inv", "nand2", "top", "a", "b", "lib/x", "sky130_fd_sc_hd__inv_1"}) {
    (void)make(lib, n);
    reference.insert(n, 0);
  }
  std::vector<std::string> order;
  lib.for_each([&](db::CellDef& d) { order.push_back(d.name()); });
  CHECK(order == reference.keys());
}

TEST_CASE("placing marks the parent modified", HI "[req:Cell instances]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "inv");
  auto* use = add_use(*top, *inv);
  CHECK(top->flags().modified);
  CHECK(use->transform == db::kIdentity);
  CHECK(use->array == db::ArrayInfo{});
  CHECK_FALSE(use->locked);
  CHECK(inv->instances() == std::vector<db::CellUse*>{use});
  const auto self = db::place(*inv, *top, {});
  REQUIRE_FALSE(self.ok());
  CHECK(self.error().code == db::codes::kUseRecursive);
}

TEST_CASE("sequential default identifiers and gap reuse", HI "[req:Instance identifier assignment]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "inv");
  CHECK(add_use(*top, *inv)->id == "inv_0");
  db::CellUse* second = add_use(*top, *inv);
  CHECK(second->id == "inv_1");
  CHECK(add_use(*top, *inv)->id == "inv_2");
  REQUIRE(db::remove_use(*second).ok());
  CHECK(add_use(*top, *inv)->id == "inv_1");
  db::PlaceOptions o;
  o.id = "inv_0";
  const auto taken = db::place(*top, *inv, o);
  REQUIRE_FALSE(taken.ok());
  CHECK(taken.error().code == db::codes::kUseIdTaken);
}

TEST_CASE("a placement without a linked id leaves the id empty and the id table untouched",
          HI "[req:Instance identifier assignment]") {
  // DBCellNewUse with a NULL id (the GDS reader): no default-id
  // scan and no DBLinkCell entry, so cd_idHash keeps Magic's order.
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "inv");
  db::PlaceOptions o;
  o.link_id = false;
  o.id = "ignored";
  db::CellUse* use = add_use(*top, *inv, o);
  CHECK(use->id.empty());
  CHECK(top->linked_use_ids().empty());
  CHECK(add_use(*top, *inv)->id == "inv_0");
  CHECK(top->linked_use_ids() == std::vector<std::string>{"inv_0"});
}

TEST_CASE("security fix M5-S3: place and remove do not make the use index rescan the use list",
          "[cap:gds-write][req:Structure ordering]") {
  // Regression: db::place and db::remove_use took CellDef::uses() for
  // writing, which marked the list touched, so the next index read (the GDS
  // reader's find_equal per SREF) rescanned every use: O(n^2) in the uses
  // of a structure (`gds read` of gf180mcu_re_efuse took over 1200 s).
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "inv");
  (void)top->take_uses_touched();
  db::CellUse* first = add_use(*top, *inv);
  (void)add_use(*top, *inv);
  CHECK_FALSE(top->take_uses_touched());
  REQUIRE(db::remove_use(*first).ok());
  CHECK_FALSE(top->take_uses_touched());
  CHECK(top->use_index().size() == 1);
  CHECK(top->uses().size() == 1);
}

namespace {

// `n` uses of `child` in `parent`, spread as a block's instances are.
void place_spread(db::CellDef& parent, db::CellDef& child, std::size_t n) {
  db::PlaceOptions o;
  o.link_id = false;
  for (std::size_t i = 0; i < n; ++i) {
    o.transform.c = static_cast<db::Coord>(i % 500) * 10;
    o.transform.f = static_cast<db::Coord>(i / 500) * 10;
    (void)db::place(parent, child, o);
  }
}

// Seconds db::remove_all_uses takes on a cell of `n` spread uses (best of three).
double clear_seconds(std::size_t n) {
  double best = 1e9;
  for (int run = 0; run < 3; ++run) {
    db::CellLibrary lib;
    auto* top = make(lib, "top");
    auto* inv = make(lib, "inv");
    place_spread(*top, *inv, n);
    const auto start = std::chrono::steady_clock::now();
    db::remove_all_uses(*top);
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    REQUIRE(top->uses().empty());
    REQUIRE(inv->instances().empty());
    best = std::min(best, took.count());
  }
  return best;
}

}  // namespace

TEST_CASE("removing uses keeps the lists in order", HI "[req:Cell instances]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "inv");
  constexpr std::size_t kUses = 1000;
  place_spread(*top, *inv, kUses);
  REQUIRE(top->uses().size() == kUses);
  db::CellUse* middle = top->uses()[1].get();
  db::CellUse* last = top->uses()[2].get();
  REQUIRE(db::remove_use(*middle).ok());
  CHECK(top->uses()[1].get() == last);
  CHECK(inv->instances().size() == kUses - 1);
  CHECK(std::find(inv->instances().begin(), inv->instances().end(), middle) == inv->instances().end());
  CHECK(inv->instances()[kUses - 3] == last);  // most recently placed first
  db::remove_all_uses(*top);
  CHECK(top->uses().empty());
  CHECK(top->use_index().size() == 0);
  CHECK(inv->instances().empty());
}

TEST_CASE("removing all uses of a cell is linear", HI "[req:Cell instances]") {
  // Regression (m10-digital-flow D18 rep-to-abstract): clearing a cell removed
  // its last use each time, and each removal scanned the parent's whole use
  // list: O(n^2) (133 s for 1 M uses on the runner). Ten times the uses
  // must take well under the hundred times a quadratic clear takes. The
  // 4x-under-8 form this replaced failed on linear code (8.2 on gcc-latest
  // runners, the larger lists leaving the cache), so the bound keeps a wide
  // gap both ways; the shorter time is floored at 2 ms so timer noise cannot
  // inflate the ratio.
  const double small = clear_seconds(10000);
  const double large = clear_seconds(100000);
  INFO("10,000 uses " << small << " s, 100,000 uses " << large << " s");
  CHECK(large / std::max(small, 0.002) < 40.0);
}

TEST_CASE("observers of a cleared cell see no destroyed use in the child lists", HI "[req:Cell instances]") {
  // Review of PR #197: remove_all_uses ran the H6 observers while the child's
  // instance list still held the uses already destroyed.
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "inv");
  place_spread(*top, *inv, 4);
  std::vector<std::size_t> seen;  // the child's list size at each removal call
  db::set_use_observer("test", [&](const db::UseChange& change) -> std::optional<hefesto::diag::Diagnostic> {
    if (change.kind == db::UseChange::Kind::removed && change.parent == top) {
      seen.push_back(inv->instances().size());
      for (const db::CellUse* u : inv->instances()) {
        CHECK(u->parent != nullptr);  // a destroyed use would be read here (ASan)
      }
    }
    return std::nullopt;
  });
  db::remove_all_uses(*top);
  db::clear_use_observer("test");
  CHECK(seen == std::vector<std::size_t>(4, 0));
}

TEST_CASE("library path stripped from base", HI "[req:Instance identifier assignment]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* nand = make(lib, "lib/nand2");
  CHECK(add_use(*top, *nand)->id == "nand2_0");
}

TEST_CASE("identifier lookup ignores array subscripts", HI "[req:Instance identifier assignment]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "inv");
  auto* u = add_use(*top, *inv);
  CHECK(db::find_use(*top, "inv_0[1,2]") == u);
  CHECK(db::find_use(*top, "inv_0[3]") == u);
  CHECK(db::find_use(*top, "nope") == nullptr);
  top->flags() = db::CellFlags{};
  REQUIRE(db::rename_use(*u, "inv_0").ok());
  CHECK_FALSE(top->flags().modified);
  REQUIRE(db::rename_use(*u, "x").ok());
  CHECK(top->flags().modified);
  CHECK_FALSE(top->flags().needs_new_timestamp);
}

TEST_CASE("read uniquification of instance ids", HI "[req:Instance identifier assignment]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "lib/inv");
  auto* a = add_use(*top, *inv);
  auto* b = add_use(*top, *inv);
  auto* c = add_use(*top, *inv);
  a->id = "dup";
  b->id = "dup";
  c->id.clear();
  // DBGenerateUniqueIds walks the uses newest first (BPlane in-box order):
  // the later "dup" keeps its id, the earlier one is renamed after c.
  CHECK(db::make_use_ids_unique(*top, true) == 2);
  CHECK(b->id == "dup");
  CHECK(c->id == "lib/inv_0");  // Q-MODEL-8: full child name in compat
  CHECK(a->id == "lib/inv_1");
  a->id.clear();
  CHECK(db::make_use_ids_unique(*top, false) == 1);
  CHECK(a->id == "inv_0");
}

TEST_CASE("array element placement", HI "[req:Arrays]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* child = make(lib, "child");
  child->set_bboxes({0, 0, 10, 10}, {0, 0, 10, 10});
  db::PlaceOptions o;
  o.transform = db::translation(100, 0);
  o.array = db::ArrayInfo{0, 3, 0, 1, 20, 15};
  auto* u = add_use(*top, *child, o);
  CHECK(db::apply(db::element_transform(*u, 2, 1), db::Point{0, 0}) == db::Point{140, 15});
  u->array = db::ArrayInfo{3, 0, 0, 0, 20, 0};
  u->transform = db::kIdentity;
  CHECK(db::apply(db::element_transform(*u, 3, 0), db::Point{0, 0}) == db::Point{0, 0});
  CHECK(db::apply(db::element_transform(*u, 0, 0), db::Point{0, 0}) == db::Point{60, 0});
}

TEST_CASE("security fix M5-S12: an element offset past the plane is held to infinity", HI "[req:Arrays]") {
  // fuzz_oasis_reader (nightly run 51708722142): ysep -3000 over 3022905
  // rows overflowed the 32-bit product (UBSan).
  const db::ArrayInfo big{0, 0, 0, 3022905, 0, -3000};
  CHECK(db::element_offset(big, 0, 3022905) == db::Point{0, db::kMinusInfinity});
  CHECK(db::element_offset(big, 0, 2) == db::Point{0, -6000});
  const db::ArrayInfo reversed{2147483647, -2147483647 - 1, 0, 0, 2147483647, 0};
  CHECK(db::element_offset(reversed, -2147483647 - 1, 0) == db::Point{db::kInfinity, 0});
  CHECK(db::element_offset(reversed, 2147483646, 0) == db::Point{db::kInfinity, 0});
  CHECK(db::element_offset(reversed, 2147483647, 0) == db::Point{0, 0});
  // An offset inside the plane is the plain product, either direction.
  const db::ArrayInfo in_plane{5, 0, 0, 0, 1000, 0};
  CHECK(db::element_offset(in_plane, 0, 0) == db::Point{5000, 0});

  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* child = make(lib, "child");
  db::PlaceOptions o;
  o.transform = db::translation(100, 0);
  o.array = big;
  auto* u = add_use(*top, *child, o);
  CHECK(db::apply(db::element_transform(*u, 0, 3022905), db::Point{0, 0}) == db::Point{100, db::kMinusInfinity});
}

TEST_CASE("arrays from root-coordinate parameters", HI "[req:Arrays]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* child = make(lib, "child");
  db::PlaceOptions o;
  o.transform = db::Transform{0, 1, 0, -1, 0, 0};
  auto* u = add_use(*top, *child, o);
  db::make_array(*u, db::invert(u->transform), db::ArrayInfo{0, 3, 0, 1, 20, 15});
  // M.a == 0 swaps the index ranges; separations go through M.
  CHECK(u->array == db::ArrayInfo{0, 1, 0, 3, -15, 20});
}

TEST_CASE("array element names", HI "[req:Array element naming]") {
  db::CellUse u;
  u.id = "inv_0";
  CHECK(db::array_element_name(u, 0, 0) == "inv_0");
  u.array = db::ArrayInfo{0, 3, 0, 1, 1, 1};
  CHECK(db::array_element_name(u, 2, 1) == "inv_0[1,2]");
  u.array = db::ArrayInfo{0, 3, 0, 0, 1, 1};
  CHECK(db::array_element_name(u, 2, 0) == "inv_0[2]");
  u.array = db::ArrayInfo{0, 0, 0, 3, 1, 1};
  CHECK(db::array_element_name(u, 0, 2) == "inv_0[2]");
}

TEST_CASE("bounding box of paint and labels", HI "[req:Bounding box and extended bounding box]") {
  HEFESTO_REQUIRE_MT(mt);
  db::CellLibrary lib;
  auto* d = lib.create("a", mt.tech->plane_count()).value();
  REQUIRE(db::paint(*d, *mt.tech, {0, 0, 10, 10}, mt.m1).ok());
  REQUIRE(db::put_label(*d, label("p", {20, 20, 20, 20})).ok());
  db::recompute_bbox(*d);
  CHECK(d->bbox() == Rect{0, 0, 20, 20});
  CHECK(d->extended_bbox() == Rect{0, 0, 20, 20});
  auto* only = lib.create("only", mt.tech->plane_count()).value();
  REQUIRE(db::put_label(*only, label("p", {5, 5, 5, 5})).ok());
  db::recompute_bbox(*only);
  CHECK(only->bbox() == Rect{5, 5, 6, 6});
  // Magic leaves the extended box at the degenerate origin box here.
  CHECK(only->extended_bbox() == Rect{0, 0, 1, 1});
  auto* empty = lib.create("empty", mt.tech->plane_count()).value();
  db::recompute_bbox(*empty);
  CHECK(empty->bbox() == Rect{0, 0, 1, 1});
}

TEST_CASE("arrayed use box and propagation to parents", HI "[req:Bounding box and extended bounding box]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* child = make(lib, "child");
  REQUIRE(db::put_label(*child, label("a", {0, 0, 10, 10})).ok());
  db::recompute_bbox(*child);
  db::PlaceOptions o;
  o.array = db::ArrayInfo{0, 3, 0, 1, 20, 15};
  auto* u = add_use(*top, *child, o);
  CHECK(u->bbox == Rect{0, 0, 70, 25});
  u->array.xsep = -20;
  db::compute_use_bbox(*u);
  CHECK(u->bbox == Rect{-60, 0, 10, 25});
  db::recompute_bbox(*top);
  CHECK(top->bbox() == Rect{-60, 0, 10, 25});
  // A change in the child repositions the use and propagates upward.
  REQUIRE(db::put_label(*child, label("b", {0, 0, 12, 10})).ok());
  db::recompute_bbox(*child);
  CHECK(top->bbox() == Rect{-60, 0, 12, 25});
  CHECK(top->flags().child_bboxes_changed);
}

TEST_CASE("a parent keeps its box when the child was shown in a window before its placement",
          HI "[req:Bounding box and extended bounding box]") {
  // Regression (golden DRC-ENG-1, CELL-TS-02): dbReComputeBboxFunc's last
  // recursion is guarded by the parent of the last cd_parents use; a window's
  // root use, never freed and older than the placement, ends the list, so
  // the parent's box is not recomputed with magic-compat ON.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    db::CellLibrary lib;
    auto* top = make(lib, "top");
    auto* child = make(lib, "child");
    REQUIRE(db::put_label(*child, label("a", {0, 0, 10, 10})).ok());
    db::recompute_bbox(*child, compat);
    child->note_window_root();  // `load child` before the placement
    auto* u = add_use(*top, *child, {});
    db::recompute_bbox(*top, compat);
    REQUIRE(top->bbox() == Rect{0, 0, 10, 10});
    REQUIRE(db::put_label(*child, label("b", {0, 0, 20, 10})).ok());
    db::recompute_bbox(*child, compat);
    CHECK(u->bbox == Rect{0, 0, 20, 10});  // the use always follows its child
    CHECK(top->bbox() == (compat ? Rect{0, 0, 10, 10} : Rect{0, 0, 20, 10}));
  }
}

TEST_CASE("a parent follows its child when the placement is older than any window load",
          HI "[req:Bounding box and extended bounding box]") {
  // Q-MODEL-32 (compat): only a window load older than every placement
  // leaves the parent stale; here both modes recompute it.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    db::CellLibrary lib;
    auto* top = make(lib, "top");
    auto* child = make(lib, "child");
    REQUIRE(db::put_label(*child, label("a", {0, 0, 10, 10})).ok());
    db::recompute_bbox(*child, compat);
    (void)add_use(*top, *child, {});
    child->note_window_root();  // shown in a window after the placement
    REQUIRE(db::put_label(*child, label("b", {0, 0, 20, 10})).ok());
    db::recompute_bbox(*child, compat);
    CHECK(top->bbox() == Rect{0, 0, 20, 10});
  }
}

TEST_CASE("outline-font text boxes extend the extended box", HI "[req:Bounding box and extended bounding box]") {
  db::CellLibrary lib;
  auto* d = make(lib, "f");
  db::Label l = label("t", {0, 0, 2, 2});
  l.font = 0;
  l.text_bbox = Rect{-5, 0, 30, 4};
  REQUIRE(db::put_label(*d, l, false, 1).ok());  // one font loaded
  db::recompute_bbox(*d);
  CHECK(d->bbox() == Rect{0, 0, 2, 2});
  CHECK(d->extended_bbox() == Rect{-5, 0, 30, 4});
}

TEST_CASE("locking marks the parent modified (Q-MODEL-13)", HI "[req:Locked instances]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "inv");
  auto* u = add_use(*top, *inv);
  top->flags() = db::CellFlags{};
  db::set_use_locked(*u, true);
  CHECK(u->locked);
  CHECK(top->flags().modified);
}

TEST_CASE("rename refused for an existing name and for internal cells", HI "[req:Renaming a cell definition]") {
  db::CellLibrary lib;
  auto* a = make(lib, "a");
  auto* b = make(lib, "b");
  auto st = lib.rename(*a, "b");
  REQUIRE_FALSE(st.ok());
  CHECK(st.error().code == db::codes::kCellExists);
  CHECK(lib.find("a") == a);
  CHECK(lib.find("b") == b);
  b->flags().internal = true;
  CHECK(lib.rename(*b, "c").error().code == db::codes::kCellInternal);
}

TEST_CASE("rename marks parents and the cell modified, vendor needs force", HI "[req:Renaming a cell definition]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* pad = make(lib, "pad");
  add_use(*top, *pad);
  top->flags() = db::CellFlags{};
  REQUIRE(lib.rename(*pad, "pad2").ok());
  CHECK(lib.find("pad") == nullptr);
  CHECK(lib.find("pad2") == pad);
  CHECK(top->flags().modified);
  CHECK(pad->flags().modified);  // Q-MODEL-15
  db::set_property(*pad, "GDS_FILE", db::PropertyValue{std::string{"x.gds"}});
  db::set_property(*pad, "GDS_START", db::PropertyValue{db::DoubleList{{12}}});
  CHECK(lib.rename(*pad, "pad3").error().code == db::codes::kCellVendor);
  REQUIRE(lib.rename(*pad, "pad3", true).ok());
  CHECK(pad->properties().find("GDS_FILE") == nullptr);
  CHECK(pad->properties().find("GDS_START") == nullptr);
  CHECK_FALSE(pad->flags().vendor_gds);
}

TEST_CASE("delete refused while instantiated", HI "[req:Deleting a cell definition]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* inv = make(lib, "inv");
  auto* u = add_use(*top, *inv);
  const auto st = lib.remove(*inv);
  REQUIRE_FALSE(st.ok());
  CHECK(st.error().code == db::codes::kCellInUse);
  CHECK(st.error().text.find("inv_0") != std::string::npos);
  REQUIRE(db::remove_use(*u).ok());
  REQUIRE(lib.remove(*inv).ok());
  CHECK(lib.find("inv") == nullptr);
  CHECK(lib.size() == 1);
}

TEST_CASE("hierarchical label naming when flattening", HI "[req:Flattening into a new cell]") {
  const auto tech = tech::builtin_technology();
  db::CellLibrary lib;
  auto* top = lib.create("top", tech->plane_count()).value();
  auto* mid = lib.create("mid", tech->plane_count()).value();
  auto* leaf = lib.create("leaf", tech->plane_count()).value();
  REQUIRE(db::put_label(*leaf, label("A", {1, 1, 1, 1}, true)).ok());
  REQUIRE(db::put_label(*top, label("T", {0, 0, 0, 0}, true)).ok());
  db::PlaceOptions y;
  y.id = "y_1";
  add_use(*mid, *leaf, y);
  db::PlaceOptions x;
  x.id = "x_0";
  add_use(*top, *mid, x);
  auto flat = db::flatten_to_new(lib, *top, "flat", *tech);
  REQUIRE(flat.ok());
  CHECK(label_texts(*flat.value()) == std::vector<std::string>{"T", "x_0/y_1.A"});
  CHECK(flat.value()->labels()[0].is_port());       // top-level ports kept
  CHECK_FALSE(flat.value()->labels()[1].is_port());
  CHECK(flat.value()->uses().empty());
  CHECK(db::flatten_to_new(lib, *top, "flat", *tech).error().code == db::codes::kCellExists);
  db::FlattenOptions top_only;
  top_only.labels = db::FlattenLabels::top_only;
  CHECK(label_texts(*db::flatten_to_new(lib, *top, "flat2", *tech, top_only).value()) ==
        std::vector<std::string>{"T"});
}

TEST_CASE("no-subcircuit flatten keeps ported children as instances", HI "[req:Descend rules]") {
  const auto tech = tech::builtin_technology();
  db::CellLibrary lib;
  auto* top = lib.create("top", tech->plane_count()).value();
  auto* a = lib.create("a", tech->plane_count()).value();
  auto* b = lib.create("b", tech->plane_count()).value();
  REQUIRE(db::put_label(*a, label("P", {0, 0, 0, 0}, true)).ok());
  REQUIRE(db::put_label(*b, label("Q", {0, 0, 0, 0})).ok());
  add_use(*top, *a);
  add_use(*top, *b);
  db::FlattenOptions o;
  o.descend = db::Descend::no_subcircuit;
  auto flat = db::flatten_to_new(lib, *top, "flat", *tech, o);
  REQUIRE(flat.ok());
  REQUIRE(flat.value()->uses().size() == 1);
  CHECK(flat.value()->uses()[0]->def == a);
  CHECK(label_texts(*flat.value()) == std::vector<std::string>{"b_0.Q"});
}

TEST_CASE("a restricting flatten tests the flattened cell itself under magic-compat",
          HI "[req:Flattening into a new cell][req:Descend rules]") {
  // Q-MODEL-33 (compat): Magic applies DBDescendSubcell to the edit cell's
  // own use, so a top cell with ports (-nosubcircuits) or without the
  // flatten property (-doproperty) flattens into an empty cell, except for
  // the -dotoplabels copy. With magic-compat OFF the root is always copied.
  HEFESTO_REQUIRE_MT(mt);
  db::CellLibrary lib;
  auto* top = lib.create("top", mt.tech->plane_count()).value();
  auto* c = lib.create("c", mt.tech->plane_count()).value();
  REQUIRE(db::paint(*top, *mt.tech, {0, 0, 10, 10}, mt.m1).ok());
  REQUIRE(db::put_label(*top, label("P", {1, 1, 1, 1}, true)).ok());
  REQUIRE(db::paint(*c, *mt.tech, {0, 0, 4, 4}, mt.m2).ok());
  REQUIRE(db::put_label(*c, label("Q", {2, 2, 2, 2})).ok());
  c->properties().put("flatten", std::string{"true"});
  db::set_property(*c, hefesto::hints::property_key("X"), db::PropertyValue{hefesto::hints::HintRegion{Rect{0, 0, 2, 2}}});
  db::recompute_bbox(*c);
  db::PlaceOptions at;
  at.id = "c_0";
  at.transform = db::translation(20, 0);
  add_use(*top, *c, at);
  db::recompute_bbox(*top);
  const db::Descend mode = GENERATE(db::Descend::no_subcircuit, db::Descend::property_flatten);
  db::FlattenOptions o;
  o.descend = mode;
  SECTION("magic-compat on: nothing is copied") {
    auto flat = db::flatten_to_new(lib, *top, "flat", *mt.tech, o);
    REQUIRE(flat.ok());
    CHECK(db::test::rects(flat.value()->plane(mt.metal1)).empty());
    CHECK(db::test::rects(flat.value()->plane(mt.metal2)).empty());
    CHECK(flat.value()->labels().empty());
    CHECK(flat.value()->uses().empty());
    CHECK(hefesto::hints::find_hint(*flat.value(), "X") == nullptr);
  }
  SECTION("magic-compat on: -dotoplabels still copies the top labels") {
    o.labels = db::FlattenLabels::top_only;
    auto flat = db::flatten_to_new(lib, *top, "flat", *mt.tech, o);
    REQUIRE(flat.ok());
    CHECK(label_texts(*flat.value()) == std::vector<std::string>{"P"});
    CHECK(db::test::rects(flat.value()->plane(mt.metal1)).empty());
    CHECK(flat.value()->uses().empty());
  }
  SECTION("magic-compat off: the root level is always copied") {
    o.magic_compat = false;
    auto flat = db::flatten_to_new(lib, *top, "flat", *mt.tech, o);
    REQUIRE(flat.ok());
    CHECK(db::test::rects(flat.value()->plane(mt.metal1)) == std::vector<Rect>{{0, 0, 10, 10}});
    CHECK(label_texts(*flat.value()) == std::vector<std::string>{"P", "c_0.Q"});
    CHECK(flat.value()->uses().empty());  // c is unported and has the property: flattened
    CHECK(db::test::rects(flat.value()->plane(mt.metal2)) == std::vector<Rect>{{20, 0, 24, 4}});
    CHECK(hefesto::hints::find_hint(*flat.value(), "X") != nullptr);  // the flattened level's hint (Q-MISC-15)
  }
}

TEST_CASE("a restricting flatten of a cell that passes its own test copies it in both modes",
          HI "[req:Flattening into a new cell]") {
  // Q-MODEL-33: the root test only matters when it fails.
  HEFESTO_REQUIRE_MT(mt);
  db::CellLibrary lib;
  auto* top = lib.create("top", mt.tech->plane_count()).value();
  REQUIRE(db::paint(*top, *mt.tech, {0, 0, 10, 10}, mt.m1).ok());
  top->properties().put("flatten", std::string{"true"});
  db::FlattenOptions o;
  o.descend = db::Descend::property_flatten;
  o.magic_compat = GENERATE(true, false);
  auto flat = db::flatten_to_new(lib, *top, "flat", *mt.tech, o);
  REQUIRE(flat.ok());
  CHECK(db::test::rects(flat.value()->plane(mt.metal1)) == std::vector<Rect>{{0, 0, 10, 10}});
}

TEST_CASE("in-place flatten of an arrayed use", HI "[req:Flattening an instance in place]") {
  const auto tech = tech::builtin_technology();
  db::CellLibrary lib;
  auto* top = lib.create("top", tech->plane_count()).value();
  auto* inv = lib.create("inv", tech->plane_count()).value();
  REQUIRE(db::put_label(*inv, label("out", {1, 1, 1, 1}, true)).ok());
  db::recompute_bbox(*inv);
  db::PlaceOptions o;
  o.array = db::ArrayInfo{0, 1, 0, 1, 10, 10};
  auto* u = add_use(*top, *inv, o);
  SECTION("magic-compat on: [x][y]") {
    REQUIRE(db::flatten_in_place(*u, *tech).ok());
    CHECK(label_texts(*top) ==
          std::vector<std::string>{"inv_0[0][0]/out", "inv_0[1][0]/out", "inv_0[0][1]/out", "inv_0[1][1]/out"});
    CHECK(top->uses().empty());
    for (const auto& l : top->labels()) {
      CHECK_FALSE(l.is_port());
    }
    CHECK(top->labels()[1].rect == Rect{11, 1, 11, 1});
  }
  SECTION("magic-compat off: [y][x] (Q-MODEL-7)") {
    db::FlattenOptions off;
    off.magic_compat = false;
    REQUIRE(db::flatten_in_place(*u, *tech, off).ok());
    CHECK(label_texts(*top)[1] == "inv_0[0][1]/out");
  }
}

TEST_CASE("flattening copies paint through the paint tables", HI "[req:Flattening into a new cell]") {
  HEFESTO_REQUIRE_MT(mt);
  db::CellLibrary lib;
  auto* child = lib.create("child", mt.tech->plane_count()).value();
  auto* top = lib.create("top", mt.tech->plane_count()).value();
  REQUIRE(db::paint(*child, *mt.tech, {0, 0, 4, 4}, mt.via1).ok());
  REQUIRE(db::paint(*top, *mt.tech, {100, 0, 120, 4}, mt.m2).ok());
  db::recompute_bbox(*child);
  db::PlaceOptions o;
  o.transform = db::translation(100, 0);
  add_use(*top, *child, o);
  auto flat = db::flatten_to_new(lib, *top, "flat", *mt.tech);
  REQUIRE(flat.ok());
  CHECK(db::test::rects(flat.value()->plane(mt.metal2)) == std::vector<Rect>{{100, 0, 104, 4}, {104, 0, 120, 4}});
  CHECK(flat.value()->plane(mt.metal2).type_at({101, 1}) == mt.via1);
  CHECK(flat.value()->bbox() == Rect{100, 0, 120, 4});
}

TEST_CASE("regression: flattening searches the use index of every cell it descends into",
          "[cap:gds-write][req:Structure ordering]") {
  // CmdFlatten's DBCellCopyAllPaint (DBTreeSrTiles) finds each cell's uses
  // with DBCellSrArea over the source's bounding box in that cell's
  // coordinates (commands/CmdFI.c:2200-2220): leaves touching the box edge
  // make the search non-surrounding, which bins a cell of 10 or more uses
  // (the writers' structure order). The flattening looped over the use
  // lists instead. magic-compat OFF searches the whole plane.
  HEFESTO_REQUIRE_MT(mt);
  for (const bool magic_compat : {true, false}) {
    db::CellLibrary lib;
    auto* leaf = lib.create("leaf", mt.tech->plane_count()).value();
    auto* mid = lib.create("mid", mt.tech->plane_count()).value();
    auto* top = lib.create("top", mt.tech->plane_count()).value();
    REQUIRE(db::paint(*leaf, *mt.tech, {0, 0, 10, 10}, mt.m1).ok());
    db::recompute_bbox(*leaf);
    for (db::Coord i = 0; i < 12; ++i) {
      db::PlaceOptions o;
      o.transform = db::translation(100 * i, 0);
      REQUIRE(db::place(*mid, *leaf, o).ok());
    }
    db::recompute_bbox(*mid);
    REQUIRE(db::place(*top, *mid, db::PlaceOptions{}).ok());
    db::recompute_bbox(*top);
    REQUIRE_FALSE(mid->use_index().state_for_test().binned);
    db::FlattenOptions options;
    options.magic_compat = magic_compat;
    auto flat = db::flatten_to_new(lib, *top, "flat", *mt.tech, options);
    REQUIRE(flat.ok());
    CHECK(db::test::rects(flat.value()->plane(mt.metal1)).size() == 12);
    CHECK(mid->use_index().state_for_test().binned == magic_compat);
  }
}

TEST_CASE("walking the hierarchy visits array elements with transforms", HI "[req:Arrays]") {
  db::CellLibrary lib;
  auto* top = make(lib, "top");
  auto* child = make(lib, "child");
  db::PlaceOptions o;
  o.array = db::ArrayInfo{0, 1, 0, 0, 10, 0};
  add_use(*top, *child, o);
  std::vector<db::Point> origins;
  db::walk_hierarchy(*top, [&](const db::CellUse&, const db::Transform& t, int) {
    origins.push_back(db::apply(t, db::Point{0, 0}));
    return true;
  });
  CHECK(origins == std::vector<db::Point>{{0, 0}, {10, 0}});
}

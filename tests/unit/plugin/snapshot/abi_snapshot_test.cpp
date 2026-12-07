// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Snapshots and batched paint enumeration through the C ABI (capability
// plugin-api, requirements "Layout access", "Snapshot paint enumeration";
// Q-PLUGIN-28). Owner: IO (m13-plugins task 9.4).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>
#include <thread>
#include <vector>

#include "bridge/abi_fixture.hpp"
#include "hefesto/plugin/snapshot/codes.hpp"

namespace {

using hefesto::plugin::test::AbiSession;
using hefesto::plugin::test::str;
namespace codes = hefesto::plugin::snapshot::codes;

std::string text(const hf_value& v) {
  return {v.s.data, v.s.len};
}

/// Every rectangle of `layer` in `cell`, `batch` at a time through the ABI.
std::string pull(AbiSession& s, hf_snapshot snap, hf_cell cell, std::string_view layer, std::uint32_t batch,
                 std::vector<std::uint32_t>* sizes = nullptr, const hf_rect* clip = nullptr) {
  hf_paint_iter iter = nullptr;
  REQUIRE(s.host().snapshot_paint_begin(s.ctx(), snap, cell, str(layer), clip, &iter) == HF_OK);
  std::vector<hf_rect> buffer(batch);
  buffer[0].struct_size = sizeof(hf_rect);
  std::string out;
  for (;;) {
    std::uint32_t n = 0;
    REQUIRE(s.host().paint_iter_next(s.ctx(), iter, buffer.data(), batch, &n) == HF_OK);
    if (sizes != nullptr) {
      sizes->push_back(n);
    }
    if (n == 0) {
      break;
    }
    for (std::uint32_t i = 0; i < n; ++i) {
      const hf_rect& r = buffer[i];
      out += std::to_string(r.x0) + ' ' + std::to_string(r.y0) + ' ' + std::to_string(r.x1) + ' ' +
             std::to_string(r.y1) + ';';
    }
  }
  CHECK(s.host().release(s.ctx(), iter) == HF_OK);
  return out;
}

}  // namespace

TEST_CASE("Batches cover the paint once through the ABI", "[cap:plugin-api][req:Snapshot paint enumeration]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  s.session.edit_new("inv");
  for (int i = 0; i < 1000; ++i) {
    const int x = (i % 40) * 20;
    const int y = (i / 40) * 20;
    s.session.ok("box values " + std::to_string(x) + "i " + std::to_string(y) + "i " + std::to_string(x + 10) +
                 "i " + std::to_string(y + 10) + "i; paint metal1");
  }
  hf_snapshot snap = nullptr;
  REQUIRE(s.host().snapshot_open(s.ctx(), &snap) == HF_OK);
  hf_cell cell = nullptr;
  REQUIRE(s.host().snapshot_cell_find(s.ctx(), snap, str("inv"), &cell) == HF_OK);
  std::vector<std::uint32_t> sizes;
  const std::string pulled = pull(s, snap, cell, "metal1", 64, &sizes);
  REQUIRE(sizes.size() == 17);
  CHECK(sizes[14] == 64);
  CHECK(sizes[15] == 40);
  CHECK(sizes[16] == 0);
  CHECK(pulled == s.session.paint("inv"));
  // Another thread reads the same snapshot (any-thread).
  std::string from_worker;
  std::thread worker{[&] { from_worker = pull(s, snap, cell, "m1", 100); }};
  worker.join();
  CHECK(from_worker == pulled);
  const hf_rect clip{sizeof(hf_rect), 0, 0, 0, 15, 15};
  CHECK(pull(s, snap, cell, "metal1", 8, nullptr, &clip) == "0 0 10 10;");
  hf_paint_iter iter = nullptr;
  CHECK(s.host().snapshot_paint_begin(s.ctx(), snap, cell, str("nolayer"), nullptr, &iter) == HF_E_NOT_FOUND);
  CHECK(s.slot.count(codes::kUnknownLayer) == 1);
  CHECK(s.host().snapshot_cell_find(s.ctx(), snap, str("missing"), &cell) == HF_E_NOT_FOUND);
  CHECK(s.slot.count(codes::kUnknownCell) == 1);
  // A buffer whose elements are too small for the 1.0 fields is refused.
  hf_rect small{};
  small.struct_size = 8;
  REQUIRE(s.host().snapshot_cell_find(s.ctx(), snap, str("inv"), &cell) == HF_OK);
  REQUIRE(s.host().snapshot_paint_begin(s.ctx(), snap, cell, str("metal1"), nullptr, &iter) == HF_OK);
  std::uint32_t n = 0;
  CHECK(s.host().paint_iter_next(s.ctx(), iter, &small, 1, &n) == HF_E_INVALID_ARG);
  CHECK(s.host().release(s.ctx(), snap) == HF_OK);
  // The iterator stays usable until released (it holds the snapshot's data).
  hf_rect one{};
  one.struct_size = sizeof one;
  CHECK(s.host().paint_iter_next(s.ctx(), iter, &one, 1, &n) == HF_OK);
  CHECK(s.host().release(s.ctx(), iter) == HF_OK);
}

TEST_CASE("Snapshot queries through the ABI", "[cap:plugin-api][req:Layout access]") {
  AbiSession s;
  s.session.edit_new("leaf");
  s.session.ok("box values 0i 0i 10i 10i; paint metal1; label A; port make; property viafix:pitch 0.34");
  s.session.edit_new("top");
  s.session.ok("box values 0i 0i 0i 0i; getcell leaf");
  hf_snapshot snap = nullptr;
  REQUIRE(s.host().snapshot_open(s.ctx(), &snap) == HF_OK);
  hf_cell top = nullptr;
  REQUIRE(s.host().snapshot_cell_find(s.ctx(), snap, str("top"), &top) == HF_OK);
  hf_value v{};
  hf_buffer owner = nullptr;
  REQUIRE(s.host().snapshot_children(s.ctx(), snap, top, &v, &owner) == HF_OK);
  REQUIRE(v.count == 1);
  const hf_value& child = v.items[0];
  REQUIRE(child.count == 14);
  const auto leaf = reinterpret_cast<hf_cell>(static_cast<std::uintptr_t>(child.items[1].i));  // NOLINT
  CHECK(child.items[2].i == 1);  // transform a
  CHECK(s.host().release(s.ctx(), owner) == HF_OK);

  REQUIRE(s.host().snapshot_cell_info(s.ctx(), snap, leaf, &v, &owner) == HF_OK);
  CHECK(text(v.items[0]) == "leaf");
  CHECK(v.items[3].i == 10);  // bbox x1
  CHECK(s.host().release(s.ctx(), owner) == HF_OK);

  REQUIRE(s.host().snapshot_labels(s.ctx(), snap, leaf, &v, &owner) == HF_OK);
  REQUIRE(v.count == 1);
  CHECK(text(v.items[0].items[0]) == "A");
  CHECK(v.items[0].items[6].i == 1);  // a port
  CHECK(s.host().release(s.ctx(), owner) == HF_OK);

  REQUIRE(s.host().snapshot_properties(s.ctx(), snap, leaf, &v, &owner) == HF_OK);
  bool found = false;
  for (std::uint64_t i = 0; i < v.count; ++i) {
    found = found || (text(v.items[i].items[0]) == "viafix:pitch" && text(v.items[i].items[1]) == "0.34");
  }
  CHECK(found);
  CHECK(s.host().release(s.ctx(), owner) == HF_OK);

  REQUIRE(s.host().snapshot_selection(s.ctx(), snap, &v, &owner) == HF_OK);
  CHECK(text(v.items[3]) == "top");  // the edit cell
  CHECK(s.host().release(s.ctx(), owner) == HF_OK);

  REQUIRE(s.host().snapshot_tech(s.ctx(), snap, &v, &owner) == HF_OK);
  CHECK(v.count >= 3);
  CHECK(s.host().release(s.ctx(), owner) == HF_OK);
  CHECK(s.host().release(s.ctx(), snap) == HF_OK);

  // layout.read is required.
  s.slot->granted = {};
  CHECK(s.host().snapshot_open(s.ctx(), &snap) == HF_E_PERMISSION);
}

TEST_CASE("snapshot_open is command-thread", "[cap:plugin-api][req:Threading rules]") {
  // Regression: snapshot_open was any-thread, read the edit cell before
  // taking the database lock, and could wait forever for a command that
  // joins the worker calling it (the dispatcher holds the lock exclusively).
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  s.session.edit_new("inv");
  s.session.ok("box values 0i 0i 10i 10i; paint metal1");
  hf_snapshot from_worker = nullptr;
  hf_status worker_status = HF_OK;
  std::thread worker{[&] { worker_status = s.host().snapshot_open(s.ctx(), &from_worker); }};
  worker.join();
  CHECK(worker_status == HF_E_WRONG_THREAD);
  CHECK(from_worker == nullptr);
  // Opened on the command thread, the snapshot is read from any thread.
  hf_snapshot snap = nullptr;
  REQUIRE(s.host().snapshot_open(s.ctx(), &snap) == HF_OK);
  hf_cell cell = nullptr;
  hf_status find_status = HF_E_INTERNAL;
  std::thread reader{[&] { find_status = s.host().snapshot_cell_find(s.ctx(), snap, str("inv"), &cell); }};
  reader.join();
  CHECK(find_status == HF_OK);
  CHECK(pull(s, snap, cell, "metal1", 8) == "0 0 10 10;");
  CHECK(s.host().release(s.ctx(), snap) == HF_OK);
}

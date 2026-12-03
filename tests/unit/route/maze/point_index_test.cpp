// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The search's point hash (capability router-maze "Path records and the
// hashed-best rule"; m10-plot-route task 14.2, round 5): the open-
// addressing PointIndex answers what std::unordered_map answers for the
// same keys, through its growth.
//
// Owner: MZ.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <random>
#include <unordered_map>

#include "route/maze/engine.hpp"

using namespace hefesto;
namespace detail = hefesto::route::maze::detail;

#define HASH_REQ "[cap:router-maze][req:Path records and the hashed-best rule]"

namespace {

using Index = detail::PointIndex<detail::PointKey, detail::PointKeyMix>;
using Reference = std::unordered_map<detail::PointKey, std::uint32_t, detail::PointKeyHash>;

constexpr char kOrients[] = {'H', 'V', 'O', 'X'};

detail::PointKey random_key(std::mt19937& rng) {
  std::uniform_int_distribution<int> coord(-300, 300);
  std::uniform_int_distribution<int> layer(0, 3);
  std::uniform_int_distribution<int> orient(0, 3);
  return detail::PointKey{db::Point{coord(rng), coord(rng)}, static_cast<std::uint32_t>(layer(rng)),
                          kOrients[orient(rng)]};
}

// Sets `key` to `id` in both; checks that the index saw the key as the
// reference did.
void store(Index& index, Reference& reference, const detail::PointKey& key, std::uint32_t id) {
  const auto [slot, fresh] = index.slot(key, detail::kNoPath);
  const bool was_new = reference.find(key) == reference.end();
  REQUIRE(fresh == was_new);
  REQUIRE(*slot == (fresh ? detail::kNoPath : reference.at(key)));
  *slot = id;
  reference[key] = id;
}

}  // namespace

TEST_CASE("the point index answers what a hash map answers through its growth", HASH_REQ) {
  Index index;
  Reference reference;
  std::mt19937 rng(5);
  CHECK(index.find(random_key(rng)) == nullptr);  // empty
  for (std::uint32_t id = 0; id < 20000; ++id) {
    store(index, reference, random_key(rng), id);
    const detail::PointKey probe = random_key(rng);
    const std::uint32_t* found = index.find(probe);
    const auto want = reference.find(probe);
    REQUIRE((found == nullptr) == (want == reference.end()));
    if (found != nullptr) {
      REQUIRE(*found == want->second);
    }
  }
  CHECK(index.size() == reference.size());
  for (const auto& [key, id] : reference) {
    const std::uint32_t* found = index.find(key);
    REQUIRE(found != nullptr);
    REQUIRE(*found == id);
  }
}

TEST_CASE("keys that differ only in layer or orientation are distinct points", HASH_REQ) {
  Index index;
  const db::Point p{7, -3};
  *index.slot(detail::PointKey{p, 0, 'H'}, detail::kNoPath).first = 1;
  *index.slot(detail::PointKey{p, 0, 'V'}, detail::kNoPath).first = 2;
  *index.slot(detail::PointKey{p, 1, 'H'}, detail::kNoPath).first = 3;
  CHECK(index.size() == 3);
  CHECK(*index.find(detail::PointKey{p, 0, 'H'}) == 1);
  CHECK(*index.find(detail::PointKey{p, 0, 'V'}) == 2);
  CHECK(*index.find(detail::PointKey{p, 1, 'H'}) == 3);
  CHECK(index.find(detail::PointKey{p, 1, 'V'}) == nullptr);
}

TEST_CASE("the point index's bytes count its whole table", HASH_REQ) {
  // The search-memory account (Q-LEGACY-48) counts the table the index
  // allocates: at least twice as many slots as keys, each a key and an id,
  // and four times as many right after a growth. The first round-5 account
  // counted a flat 48 bytes per key, half the table after a growth.
  Index index;
  CHECK(index.bytes() == 0);
  std::mt19937 rng(7);
  std::size_t most_per_key = 0;
  for (std::uint32_t id = 0; id < 5000; ++id) {
    *index.slot(random_key(rng), detail::kNoPath).first = id;
    REQUIRE(index.bytes() >= 2 * index.size() * (sizeof(detail::PointKey) + sizeof(std::uint32_t)));
    most_per_key = std::max(most_per_key, index.bytes() / index.size());
  }
  CHECK(most_per_key >= 4 * (sizeof(detail::PointKey) + sizeof(std::uint32_t)));
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SHA-256 with the CPU's instructions agrees with the portable form, and
// Sha256 gives the FIPS 180-4 digests however the input is split.
//
// Owner: PDK (openspec/changes/m1-core-viewer/design.md, D2).

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "hefesto/pdk/sha256.hpp"
#include "pdk/sha256_blocks.hpp"

namespace pdk = hefesto::pdk;
namespace detail = hefesto::pdk::detail;

#define SHA_TAGS "[cap:hefesto-pdk-manager][req:Download integrity verification]"

TEST_CASE("the SHA-256 instruction form gives the portable form's state on random blocks", SHA_TAGS) {
  const detail::Sha256BlockFunction hardware = detail::sha256_blocks_hardware();
  if (hardware == nullptr) {
    SKIP("no SHA-256 instructions on this CPU or target");
  }
  std::mt19937 random{20261218};
  for (const std::size_t blocks : {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{7}, std::size_t{64}}) {
    INFO(blocks);
    std::vector<std::uint8_t> data(blocks * 64);
    for (std::uint8_t& b : data) {
      b = static_cast<std::uint8_t>(random());
    }
    detail::Sha256State portable{};
    for (std::uint32_t& word : portable) {
      word = static_cast<std::uint32_t>(random());  // mt19937::result_type is 64-bit on LP64 Linux
    }
    detail::Sha256State fast = portable;
    detail::sha256_blocks_portable(portable, data.data(), blocks);
    hardware(fast, data.data(), blocks);
    CHECK(fast == portable);
  }
}

TEST_CASE("Sha256 gives the FIPS 180-4 digests whatever the update sizes", SHA_TAGS) {
  const std::string million(1000000, 'a');
  const std::string expected = "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0";
  for (const std::size_t piece : {std::size_t{1}, std::size_t{63}, std::size_t{64}, std::size_t{65}, std::size_t{1000},
                                  million.size()}) {
    INFO(piece);
    pdk::Sha256 hash;
    for (std::size_t at = 0; at < million.size(); at += piece) {
      hash.update(std::string_view{million}.substr(at, piece));
    }
    CHECK(hash.finish_hex() == expected);
  }
  pdk::Sha256 two_blocks;
  two_blocks.update("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq");
  CHECK(two_blocks.finish_hex() == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  pdk::Sha256 empty;
  empty.update({});
  CHECK(empty.finish_hex() == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
}

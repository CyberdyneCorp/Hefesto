// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// SHA-256 with the CPU's instructions and the x86 vector-schedule form
// agree with the portable form, the portable form gives the FIPS digest, and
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

namespace {

/// `form` leaves the state the portable form leaves, from random states over random blocks.
void check_against_portable(detail::Sha256BlockFunction form) {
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
    form(fast, data.data(), blocks);
    CHECK(fast == portable);
  }
}

}  // namespace

TEST_CASE("the SHA-256 instruction form gives the portable form's state on random blocks", SHA_TAGS) {
  const detail::Sha256BlockFunction hardware = detail::sha256_blocks_hardware();
  if (hardware == nullptr) {
    SKIP("no SHA-256 instructions on this CPU or target");
  }
  check_against_portable(hardware);
}

TEST_CASE("the x86 vector-schedule form gives the portable form's state on random blocks", SHA_TAGS) {
  const detail::Sha256BlockFunction vector = detail::sha256_blocks_vector();
  if (vector == nullptr) {
    SKIP("no AVX and BMI2 on this CPU, or not x86");
  }
  check_against_portable(vector);
}

TEST_CASE("the portable form gives the FIPS 180-4 digest of one padded block", SHA_TAGS) {
  // "abc" padded to one block: 0x80 after the message, the bit length 24 last.
  std::vector<std::uint8_t> block(64, 0);
  block[0] = 'a';
  block[1] = 'b';
  block[2] = 'c';
  block[3] = 0x80;
  block[63] = 24;
  detail::Sha256State state{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                            0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  detail::sha256_blocks_portable(state, block.data(), 1);
  const detail::Sha256State expected{0xba7816bf, 0x8f01cfea, 0x414140de, 0x5dae2223,
                                     0xb00361a3, 0x96177a9c, 0xb410ff61, 0xf20015ad};
  CHECK(state == expected);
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

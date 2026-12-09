// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto/platform/signature.hpp (m13-operations tasks 3.1-3.3, design D7):
// RFC 8032 section 7.1 vectors, single flipped bits in key, message and
// signature, one-shot and streaming SHA-256, and fixed digests that every CI
// platform (Linux x86_64 and aarch64 with libsodium, macOS with CryptoKit)
// must reproduce.

#include "hefesto/platform/signature.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using hefesto::platform::Sha256Digest;
using hefesto::platform::Sha256Stream;

struct Vector {
  std::string_view name;
  std::string_view public_key;
  std::string_view message;
  std::string_view signature;
};

#define HEFESTO_RFC8032_VECTOR(name, pk, msg, sig) Vector{name, pk, msg, sig},
constexpr std::array kVectors{
#include "rfc8032_vectors.inc"
};
#undef HEFESTO_RFC8032_VECTOR

std::uint8_t nibble(char c) {
  return static_cast<std::uint8_t>(c <= '9' ? c - '0' : c - 'a' + 10);
}

std::vector<std::uint8_t> from_hex(std::string_view hex) {
  std::vector<std::uint8_t> out;
  for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
    out.push_back(static_cast<std::uint8_t>(nibble(hex[i]) << 4U | nibble(hex[i + 1])));
  }
  return out;
}

std::string to_hex(std::span<const std::uint8_t> bytes) {
  constexpr std::string_view digits = "0123456789abcdef";
  std::string out;
  for (const std::uint8_t b : bytes) {
    out += digits[b >> 4U];
    out += digits[b & 0x0FU];
  }
  return out;
}

std::span<const std::uint8_t> as_bytes(std::string_view text) {
  return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

template <std::size_t N>
std::array<std::uint8_t, N> fixed(const std::vector<std::uint8_t>& bytes) {
  REQUIRE(bytes.size() == N);
  std::array<std::uint8_t, N> out{};
  std::copy(bytes.begin(), bytes.end(), out.begin());
  return out;
}

struct Decoded {
  std::array<std::uint8_t, 32> key;
  std::vector<std::uint8_t> message;
  std::array<std::uint8_t, 64> signature;

  [[nodiscard]] bool verifies() const {
    return hefesto::platform::verify_ed25519(key, message, signature);
  }
};

Decoded decode(const Vector& v) {
  return {fixed<32>(from_hex(v.public_key)), from_hex(v.message), fixed<64>(from_hex(v.signature))};
}

}  // namespace

TEST_CASE("RFC 8032 section 7.1 Ed25519 vectors verify",
          "[cap:hefesto-licensing][req:Third-party libraries for cryptography, networking and data formats]") {
  REQUIRE(kVectors.size() == 5);
  for (const Vector& v : kVectors) {
    INFO("TEST " << v.name);
    CHECK(decode(v).verifies());
  }
  CHECK(decode(kVectors[3]).message.size() == 1023);  // TEST 1024
}

TEST_CASE("A flipped bit in the key, the message or the signature fails verification",
          "[cap:hefesto-licensing][req:Third-party libraries for cryptography, networking and data formats]") {
  for (const Vector& v : kVectors) {
    INFO("TEST " << v.name);
    for (const std::size_t bit : {std::size_t{0}, std::size_t{7}, std::size_t{100}, std::size_t{255}}) {
      INFO("bit " << bit);
      Decoded key = decode(v);
      key.key.at(bit / 8) ^= static_cast<std::uint8_t>(1U << (bit % 8));
      CHECK_FALSE(key.verifies());

      Decoded sig = decode(v);
      sig.signature.at(bit / 8) ^= static_cast<std::uint8_t>(1U << (bit % 8));
      CHECK_FALSE(sig.verifies());
      sig.signature = decode(v).signature;
      sig.signature.at(32 + bit / 8) ^= static_cast<std::uint8_t>(1U << (bit % 8));
      CHECK_FALSE(sig.verifies());
    }
    Decoded msg = decode(v);
    if (msg.message.empty()) {
      msg.message.push_back(0);
    } else {
      msg.message.back() ^= 0x01U;
    }
    CHECK_FALSE(msg.verifies());
  }
}

TEST_CASE("Malformed keys and signatures are refused without throwing",
          "[cap:hefesto-licensing][req:Third-party libraries for cryptography, networking and data formats]") {
  const Decoded good = decode(kVectors[0]);
  Decoded zero_sig = good;
  zero_sig.signature.fill(0);
  CHECK_FALSE(zero_sig.verifies());
  Decoded ones_key = good;
  ones_key.key.fill(0xFF);
  CHECK_FALSE(ones_key.verifies());
  Decoded big_s = good;  // S >= L is not a canonical scalar
  std::fill(big_s.signature.begin() + 32, big_s.signature.end(), std::uint8_t{0xFF});
  CHECK_FALSE(big_s.verifies());
}

TEST_CASE("SHA-256 digests are the same fixed values on every platform",
          "[cap:hefesto-licensing][req:Third-party libraries for cryptography, networking and data formats]") {
  using hefesto::platform::sha256;
  CHECK(to_hex(sha256({})) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(to_hex(sha256(as_bytes("abc"))) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(to_hex(sha256(as_bytes("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"))) ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  const std::string million(1'000'000, 'a');
  CHECK(to_hex(sha256(as_bytes(million))) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST_CASE("Streaming SHA-256 equals the one-shot digest for every split",
          "[cap:hefesto-licensing][req:Third-party libraries for cryptography, networking and data formats]") {
  std::vector<std::uint8_t> data(1024);
  for (std::size_t i = 0; i < data.size(); ++i) {
    data[i] = static_cast<std::uint8_t>(i & 0xFFU);
  }
  const Sha256Digest whole = hefesto::platform::sha256(data);
  CHECK(to_hex(whole) == "785b0751fc2c53dc14a4ce3d800e69ef9ce1009eb327ccf458afe09c242c26c9");

  Sha256Stream stream;
  for (const std::size_t chunk : {std::size_t{1}, std::size_t{3}, std::size_t{63}, std::size_t{64},
                                  std::size_t{65}, std::size_t{1000}, std::size_t{1024}}) {
    INFO("chunk " << chunk);
    const std::span<const std::uint8_t> all(data);
    for (std::size_t at = 0; at < all.size(); at += chunk) {
      stream.update(all.subspan(at, std::min(chunk, all.size() - at)));
    }
    stream.update({});  // empty updates change nothing
    CHECK(stream.finish() == whole);  // finish() also starts a new digest
  }
  CHECK(stream.finish() == hefesto::platform::sha256({}));
}

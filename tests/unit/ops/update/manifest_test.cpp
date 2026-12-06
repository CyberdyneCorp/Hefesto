// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Update manifest verification and reading (capability
// hefesto-product-operations "Update manifest and verification",
// "Operations input limits"; openspec/changes/m13-operations tasks.md 3.4,
// 8.1; Q-TAPEOUT-136, -137, -153). Most cases sign with the fake crypto
// service of support/doubles.hpp; the script-signed manifests of
// tests/data/ops/manifests are verified with the real Ed25519 service when
// this build has src/platform_crypto. The limits apply in both
// magic-compat modes (the reader reads no compat setting).
//
// Owner: UPDATE.

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/ops/update/codes.hpp"
#include "hefesto/ops/update/manifest.hpp"
#include "support/doubles.hpp"

#if defined(HEFESTO_OPS_HAVE_PLATFORM_CRYPTO)
#include "hefesto/platform/signature.hpp"
#endif

namespace ops = hefesto::ops;
namespace update = hefesto::ops::update;
namespace codes = hefesto::ops::update::codes;

#define UPDATE_TAGS "[cap:hefesto-product-operations][req:Update manifest and verification]"
#define LIMIT_TAGS "[cap:hefesto-product-operations][req:Operations input limits]"

namespace {

constexpr std::string_view kKeyId = "hefesto-test-ed25519";

std::array<std::uint8_t, 32> fake_key() {
  std::array<std::uint8_t, 32> key{};
  for (std::size_t i = 0; i < key.size(); ++i) {
    key[i] = static_cast<std::uint8_t>(i * 7 + 1);
  }
  return key;
}

update::KeyRing fake_ring() {
  return update::KeyRing{{update::PublicKey{std::string{kKeyId}, fake_key(), true}}, ops::test::fake_crypto()};
}

std::string read_data(const std::string& name) {
  std::ifstream in(std::string{HEFESTO_TEST_DATA_DIR} + "/manifests/" + name, std::ios::binary);
  REQUIRE(in);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

nlohmann::ordered_json base_manifest() {
  return nlohmann::ordered_json::parse(read_data("stable.json"));
}

std::span<const std::byte> bytes(const std::string& text) {
  return std::as_bytes(std::span{text.data(), text.size()});
}

/// verify_and_read of `text`, fake-signed with the test key id.
hefesto::diag::Outcome<update::Manifest> read_signed(const std::string& text) {
  return update::verify_and_read(bytes(text), ops::test::fake_signature_line(kKeyId, fake_key(), text), fake_ring());
}

std::string code_of(const hefesto::diag::Outcome<update::Manifest>& r) {
  return r.ok() ? std::string{} : r.error().code;
}

std::string code_of_json(const nlohmann::ordered_json& j) {
  return code_of(read_signed(j.dump()));
}

}  // namespace

TEST_CASE("a signed manifest is verified and read", UPDATE_TAGS) {
  const std::string text = read_data("stable.json");
  const auto m = read_signed(text);
  REQUIRE(m.ok());
  CHECK(m.value().channel == "stable");
  CHECK(m.value().version == "1.2.0");
  CHECK(m.value().published == "2026-12-01T00:00:00Z");
  CHECK(m.value().minimum_os.at("macos") == "14.0");
  REQUIRE(m.value().artifacts.size() == 5);
  CHECK(m.value().artifacts[0].kind == update::PackageKind::macos_zip);
  CHECK(m.value().artifacts[0].size == 4096);
}

TEST_CASE("Manifest altered after signing", UPDATE_TAGS) {
  // GIVEN a stable manifest signed with the test key, with one byte of its version changed afterwards
  const std::string original = read_data("stable.json");
  const std::string line = ops::test::fake_signature_line(kKeyId, fake_key(), original);
  std::string altered = original;
  altered.replace(altered.find("1.2.0"), 5, "1.3.0");
  // WHEN a test build checks for updates
  const auto r = update::verify_and_read(bytes(altered), line, fake_ring());
  // THEN the manifest is refused before it is parsed, and no update is offered
  CHECK(code_of(r) == codes::kBadSignature);
  // Refused before parsing: a signed text altered into invalid JSON still
  // fails on the signature, never on the JSON.
  CHECK(code_of(update::verify_and_read(bytes(std::string{"{not json"}), line, fake_ring())) == codes::kBadSignature);
}

TEST_CASE("the update limits: 64 KiB manifest, 512-byte signature line, depth 8, 32 artifacts", LIMIT_TAGS) {
  // Oversized manifest: refused at the limit, before the signature line is read.
  const std::string big(64 * 1024 + 1, ' ');
  const auto too_big = update::verify_and_read(bytes(big), "x", fake_ring());
  CHECK(code_of(too_big) == codes::kManifestTooLarge);
  CHECK(too_big.error().text.find("64 KiB") != std::string::npos);
  // Signature line over 512 bytes.
  const auto long_line = update::parse_signature_line(std::string(513, 'a'));
  REQUIRE_FALSE(long_line.ok());
  CHECK(long_line.error().code == codes::kSignatureLine);
  CHECK(long_line.error().text.find("512") != std::string::npos);
  // Depth 9.
  auto deep = base_manifest();
  deep["notes_url"] = nlohmann::ordered_json::parse("[[[[[[[[1]]]]]]]]");
  CHECK(code_of_json(deep) == codes::kManifestJson);
  // 33 artifacts.
  auto many = base_manifest();
  while (many["artifacts"].size() < 33) {
    many["artifacts"].push_back(many["artifacts"][0]);
  }
  CHECK(code_of_json(many) == codes::kTooManyArtifacts);
  many["artifacts"].erase(many["artifacts"].begin());
  CHECK(code_of_json(many).empty());  // exactly 32 is accepted
}

TEST_CASE("signature lines are one line: key id, one space, 88 base64 characters", UPDATE_TAGS) {
  const std::string good = ops::test::fake_signature_line(kKeyId, fake_key(), "x");
  CHECK(update::parse_signature_line(good).ok());
  CHECK(update::parse_signature_line(good.substr(0, good.size() - 1)).ok());  // no final newline
  for (const std::string& bad : {std::string{""}, std::string{"hefesto-test-ed25519"}, good + "\n",
                                 "hefesto-test-ed25519  " + good.substr(kKeyId.size() + 1),
                                 std::string{"bad/id "} + good.substr(kKeyId.size() + 1),
                                 std::string{kKeyId} + " AAAA==\n", std::string{kKeyId} + " " + std::string(88, '!')}) {
    INFO(bad);
    CHECK_FALSE(update::parse_signature_line(bad).ok());
  }
}

TEST_CASE("an unknown key or a build without crypto refuses the manifest", UPDATE_TAGS) {
  const std::string text = read_data("stable.json");
  const std::string other_key = ops::test::fake_signature_line("release-2027", fake_key(), text);
  CHECK(code_of(update::verify_and_read(bytes(text), other_key, fake_ring())) == codes::kUnknownKey);
  const update::KeyRing no_crypto{{update::PublicKey{std::string{kKeyId}, fake_key(), true}}, ops::CryptoPort{}};
  const std::string line = ops::test::fake_signature_line(kKeyId, fake_key(), text);
  CHECK(code_of(update::verify_and_read(bytes(text), line, no_crypto)) == codes::kNoCrypto);
}

TEST_CASE("every hefesto-update/1 schema rule refuses with OPS-UPDATE-007", UPDATE_TAGS) {
  const auto with = [](auto&& mutate) {
    auto j = base_manifest();
    mutate(j);
    return code_of_json(j);
  };
  using J = nlohmann::ordered_json;
  CHECK(with([](J& j) { j.erase("notes_url"); }) == codes::kSchema);
  CHECK(with([](J& j) { j["extra"] = 1; }) == codes::kSchema);
  CHECK(with([](J& j) { j["format"] = "hefesto-update/2"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["channel"] = "nightly"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["version"] = "1.2"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["published"] = "2026-12-01 00:00:00"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["notes_url"] = "http://example.com/notes"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["minimum_os"]["windows"] = "10"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["minimum_os"]["macos"] = "fourteen"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["key_id"] = "release-2027"; }) == codes::kSchema);  // differs from the signature's
  CHECK(with([](J& j) { j["artifacts"] = J::object(); }) == codes::kSchema);
  CHECK(with([](J& j) { j["artifacts"][0]["platform"] = "windows"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["artifacts"][0]["arch"] = "riscv64"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["artifacts"][0]["kind"] = "rpm"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["artifacts"][0]["url"] = "ftp://127.0.0.1/x"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["artifacts"][0]["size"] = 0; }) == codes::kSchema);
  CHECK(with([](J& j) { j["artifacts"][0]["size"] = -1; }) == codes::kSchema);
  CHECK(with([](J& j) { j["artifacts"][0]["sha256"] = "ABC"; }) == codes::kSchema);
  CHECK(with([](J& j) { j["artifacts"][0].erase("sha256"); }) == codes::kSchema);
  CHECK(with([](J& j) { j["artifacts"][0]["signed"] = true; }) == codes::kSchema);
  CHECK(code_of(read_signed("{\"format\":")) == codes::kManifestJson);
}

TEST_CASE("the release key file ships with no release key", UPDATE_TAGS) {
  std::ifstream in(std::string{HEFESTO_SOURCE_DIR} + "/assets/ops/release-keys.json");
  std::stringstream text;
  text << in.rdbuf();
  const auto keys = update::read_key_file(text.str());
  REQUIRE(keys.ok());
  CHECK(keys.value().empty());
  CHECK_FALSE(update::read_key_file(R"({"format":"hefesto-keys/1","keys":[{"id":"a","ed25519":"00"}]})").ok());
  std::string five = R"({"format":"hefesto-keys/1","keys":[)";
  for (int i = 0; i < 5; ++i) {
    five += std::string{i == 0 ? "" : ","} + R"({"id":"k)" + std::to_string(i) + R"(","ed25519":")" +
            std::string(64, '0') + "\"}";
  }
  CHECK_FALSE(update::read_key_file(five + "]}").ok());  // at most four keys
}

TEST_CASE("the test key is in the key ring only with HEFESTO_OPS_TEST_KEYS=ON", UPDATE_TAGS) {
  const auto ring = update::builtin_key_ring();
#if defined(HEFESTO_OPS_TEST_KEYS_ON)
  CHECK(update::test_keys_enabled());
  REQUIRE(ring.find(kKeyId) != nullptr);
  CHECK(ring.find(kKeyId)->test_only);
#else
  CHECK_FALSE(update::test_keys_enabled());
  CHECK(ring.find(kKeyId) == nullptr);
#endif
  // A ring without the test key (a build with HEFESTO_OPS_TEST_KEYS=OFF)
  // refuses a manifest signed by tools/ops/sign_manifest.py with it.
  const update::KeyRing release_only{{}, ops::test::fake_crypto()};
  const std::string text = read_data("stable.json");
  CHECK(code_of(update::verify_and_read(bytes(text), read_data("stable.json.sig"), release_only)) ==
        codes::kUnknownKey);
}

#if defined(HEFESTO_OPS_HAVE_PLATFORM_CRYPTO) && defined(HEFESTO_OPS_TEST_KEYS_ON)
TEST_CASE("a manifest signed by sign_manifest.py verifies with the real Ed25519 service", UPDATE_TAGS) {
  // One ring: begin() and end() of two temporaries read past the first one (ASan).
  const update::KeyRing builtin = update::builtin_key_ring();
  const update::KeyRing ring{std::vector<update::PublicKey>(builtin.keys().begin(), builtin.keys().end()),
                             ops::CryptoPort{
                                 [](std::span<const std::uint8_t, 32> k, std::span<const std::uint8_t> m,
                                    std::span<const std::uint8_t, 64> s) noexcept {
                                   return hefesto::platform::verify_ed25519(k, m, s);
                                 },
                                 [](std::span<const std::uint8_t> d) noexcept { return hefesto::platform::sha256(d); }}};
  for (const std::string& name : std::vector<std::string>{"stable.json", "stable-old.json", "beta.json"}) {
    INFO(name);
    const std::string text = read_data(name);
    CHECK(update::verify_and_read(bytes(text), read_data(name + ".sig"), ring).ok());
  }
  const std::string altered = read_data("stable-altered.json");
  CHECK(code_of(update::verify_and_read(bytes(altered), read_data("stable-altered.json.sig"), ring)) ==
        codes::kBadSignature);
}
#endif

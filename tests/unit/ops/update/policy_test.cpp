// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Update policy, artifact checks and install plans (capability
// hefesto-product-operations "Update manifest and verification", "Desktop
// update channels"; openspec/changes/m13-operations tasks.md 8.2, 8.3;
// Q-TAPEOUT-138, -139). Native: the same in both magic-compat modes.
//
// Owner: UPDATE.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <span>
#include <string>
#include <vector>

#include "hefesto/ops/update/codes.hpp"
#include "hefesto/ops/update/policy.hpp"
#include "support/doubles.hpp"

namespace consent = hefesto::ops::consent;
namespace ops = hefesto::ops;
namespace update = hefesto::ops::update;
namespace codes = hefesto::ops::update::codes;

#define UPDATE_TAGS "[cap:hefesto-product-operations][req:Update manifest and verification]"
#define CHANNEL_TAGS "[cap:hefesto-product-operations][req:Desktop update channels]"

namespace {

update::Manifest manifest(std::string channel, std::string version, std::string published) {
  update::Manifest m;
  m.channel = std::move(channel);
  m.version = std::move(version);
  m.published = std::move(published);
  m.minimum_os = {{"macos", "14.0"}, {"linux", "2.28"}};
  m.notes_url = "https://127.0.0.1:8443/notes.html";
  m.key_id = "hefesto-test-ed25519";
  update::Artifact mac;
  mac.platform = update::Platform::macos;
  mac.arch = "arm64";
  mac.kind = update::PackageKind::macos_zip;
  mac.url = "https://127.0.0.1:8443/hefesto.zip";
  mac.size = 4;
  mac.sha256 = ops::test::fake_sha256(std::vector<std::uint8_t>{1, 2, 3, 4});
  update::Artifact appimage = mac;
  appimage.platform = update::Platform::linux_os;
  appimage.arch = "x86_64";
  appimage.kind = update::PackageKind::appimage;
  m.artifacts = {mac, appimage};
  return m;
}

update::InstalledState installed(std::string version, consent::Channel channel = consent::Channel::stable) {
  update::InstalledState s;
  s.version = std::move(version);
  s.platform = update::Platform::macos;
  s.arch = "arm64";
  s.kind = update::PackageKind::macos_zip;
  s.os_version = "14.5";
  s.channel = channel;
  return s;
}

std::string code_of(const hefesto::diag::Outcome<update::Offer>& r) {
  return r.ok() ? std::string{} : r.error().code;
}

std::vector<std::byte> payload(std::vector<std::uint8_t> raw) {
  std::vector<std::byte> out(raw.size());
  std::transform(raw.begin(), raw.end(), out.begin(), [](std::uint8_t b) { return std::byte{b}; });
  return out;
}

}  // namespace

TEST_CASE("Rollback refused", UPDATE_TAGS) {
  // GIVEN an installed version 1.2.0 WHEN a validly signed manifest offers 1.1.9 THEN no update is offered
  CHECK(code_of(update::evaluate(manifest("stable", "1.1.9", "2026-12-01T00:00:00Z"), installed("1.2.0"))) ==
        codes::kNotNewer);
  CHECK(code_of(update::evaluate(manifest("stable", "1.2.0", "2026-12-01T00:00:00Z"), installed("1.2.0"))) ==
        codes::kNotNewer);
  const auto offer = update::evaluate(manifest("stable", "1.2.1", "2026-12-01T00:00:00Z"), installed("1.2.0"));
  REQUIRE(offer.ok());
  CHECK(offer.value().version == "1.2.1");
  CHECK(offer.value().artifact.kind == update::PackageKind::macos_zip);
}

TEST_CASE("a manifest published before the channel's last accepted one is refused (freeze)", UPDATE_TAGS) {
  auto state = installed("1.0.0");
  state.last_published = "2026-12-01T00:00:00Z";
  CHECK(code_of(update::evaluate(manifest("stable", "1.2.0", "2026-11-30T23:59:59Z"), state)) == codes::kStale);
  CHECK(update::evaluate(manifest("stable", "1.2.0", "2026-12-01T00:00:00Z"), state).ok());
}

TEST_CASE("switching from beta to stable offers stable only when it is newer than the installed beta",
          CHANNEL_TAGS) {
  const auto on_stable = installed("1.3.0-beta.2", consent::Channel::stable);
  CHECK(code_of(update::evaluate(manifest("stable", "1.2.0", "2026-12-01T00:00:00Z"), on_stable)) ==
        codes::kNotNewer);
  CHECK(update::evaluate(manifest("stable", "1.3.0", "2026-12-01T00:00:00Z"), on_stable).ok());
  CHECK(code_of(update::evaluate(manifest("beta", "1.3.0", "2026-12-01T00:00:00Z"), on_stable)) ==
        codes::kWrongChannel);
  const auto on_beta = installed("1.3.0-beta.2", consent::Channel::beta);
  CHECK(update::evaluate(manifest("beta", "1.3.0-beta.3", "2026-12-01T00:00:00Z"), on_beta).ok());
}

TEST_CASE("no offer without an artifact for this computer or on an older OS", UPDATE_TAGS) {
  auto state = installed("1.0.0");
  state.kind = update::PackageKind::deb;
  CHECK(code_of(update::evaluate(manifest("stable", "1.2.0", "2026-12-01T00:00:00Z"), state)) == codes::kNoArtifact);
  state = installed("1.0.0");
  state.os_version = "13.6";
  CHECK(code_of(update::evaluate(manifest("stable", "1.2.0", "2026-12-01T00:00:00Z"), state)) == codes::kNoArtifact);
  state.os_version = "";
  CHECK(code_of(update::evaluate(manifest("stable", "1.2.0", "2026-12-01T00:00:00Z"), state)) == codes::kNoArtifact);
}

TEST_CASE("the update state keeps the last accepted manifest per channel", UPDATE_TAGS) {
  update::UpdateState state;
  update::accept(state, manifest("stable", "1.2.0", "2026-12-01T00:00:00Z"));
  update::accept(state, manifest("stable", "1.1.0", "2026-11-01T00:00:00Z"));  // older: kept the newer
  update::accept(state, manifest("beta", "1.3.0-beta.2", "2026-12-02T00:00:00Z"));
  const std::string text = update::update_state_text(state);
  CHECK(text ==
        R"({"version":1,"last_published":{"beta":"2026-12-02T00:00:00Z","stable":"2026-12-01T00:00:00Z"}})"
        "\n");
  std::vector<hefesto::diag::Diagnostic> warnings;
  const auto read = update::read_update_state(text, warnings);
  CHECK(warnings.empty());
  CHECK(read.last_published == state.last_published);
  for (const std::string_view bad : {"[]", "{\"version\":2,\"last_published\":{}}",
                                     "{\"version\":1,\"last_published\":{\"stable\":\"yesterday\"}}",
                                     // Regression (review of PR #189, finding 2): a wrong-typed version threw.
                                     "{\"version\":\"1\",\"last_published\":{}}", "{\"version\":[1],\"last_published\":{}}"}) {
    INFO(bad);
    std::vector<hefesto::diag::Diagnostic> w;
    CHECK(update::read_update_state(bad, w).last_published.empty());
    REQUIRE(w.size() == 1);
    CHECK(w.front().code == codes::kStateMalformed);
  }
}

TEST_CASE("Tampered update", CHANNEL_TAGS) {
  const auto m = manifest("stable", "1.2.0", "2026-12-01T00:00:00Z");
  const auto crypto = ops::test::fake_crypto();
  CHECK(update::verify_artifact(m.artifacts[0], payload({1, 2, 3, 4}), crypto).ok());
  // WHEN a downloaded update's digest does not verify THEN it is discarded with an error diagnostic
  const auto tampered = update::verify_artifact(m.artifacts[0], payload({1, 2, 3, 5}), crypto);
  REQUIRE_FALSE(tampered.ok());
  CHECK(tampered.error().code == codes::kTampered);
  CHECK(tampered.error().severity == hefesto::diag::Severity::error);
  const auto longer = update::verify_artifact(m.artifacts[0], payload({1, 2, 3, 4, 5}), crypto);
  REQUIRE_FALSE(longer.ok());
  CHECK(longer.error().code == codes::kTampered);
  CHECK(update::verify_artifact(m.artifacts[0], payload({1, 2, 3, 4}), ops::CryptoPort{}).error().code ==
        codes::kNoCrypto);
}

TEST_CASE("No download without confirmation: every install plan starts by asking", CHANNEL_TAGS) {
  const auto offer = update::evaluate(manifest("stable", "1.2.0", "2026-12-01T00:00:00Z"), installed("1.0.0")).value();
  using enum update::InstallStep;
  const auto mac = update::plan_install(offer, update::PackageKind::macos_zip);
  CHECK(mac.steps == std::vector<update::InstallStep>{confirm_download, download, verify, unpack_to_staging,
                                                      verify_code_signature, confirm_restart, swap_at_quit});
  CHECK(mac.download_url == "https://127.0.0.1:8443/hefesto.zip");
  CHECK(mac.size == 4);
  const auto appimage = update::plan_install(offer, update::PackageKind::appimage);
  CHECK(appimage.steps.front() == confirm_download);
  CHECK(appimage.steps.back() == rename_over_running);
  const auto deb = update::plan_install(offer, update::PackageKind::deb);
  CHECK(deb.steps == std::vector<update::InstallStep>{notify_package_manager});
  CHECK(deb.download_url.empty());
  CHECK(deb.message.find("package manager") != std::string::npos);
}

TEST_CASE("the feed check requests are shown as their exact bytes", UPDATE_TAGS) {
  const auto text = update::feed_request_text("https://127.0.0.1:8443/feed/", consent::Channel::beta,
                                              update::user_agent("0.0.1", "macOS", "arm64"));
  REQUIRE(text.has_value());
  CHECK(*text ==
        "GET /feed/channels/beta.json HTTP/1.1\r\nHost: 127.0.0.1:8443\r\nUser-Agent: Hefesto/0.0.1 (macOS; arm64)\r\n"
        "Accept: application/json\r\n\r\n"
        "GET /feed/channels/beta.json.sig HTTP/1.1\r\nHost: 127.0.0.1:8443\r\nUser-Agent: Hefesto/0.0.1 (macOS; "
        "arm64)\r\nAccept: text/plain\r\n\r\n");
  CHECK_FALSE(update::feed_request_text("", consent::Channel::stable, "ua").has_value());
  CHECK_FALSE(update::feed_request_text("http://example.com/", consent::Channel::stable, "ua").has_value());
}

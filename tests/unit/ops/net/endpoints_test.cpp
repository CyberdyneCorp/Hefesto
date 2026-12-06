// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Operations endpoints and their URL policy (capability
// hefesto-product-operations "Operations endpoints and offline operation",
// "Operations input limits"; openspec/changes/m13-operations tasks.md 2.5;
// Q-TAPEOUT-135, -153). The limits apply with magic-compat ON and OFF (the
// policy reads no compat setting).
//
// Owner: NET (the round-1 core workstream's tests).

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/ops/consent/keys.hpp"
#include "hefesto/ops/net/codes.hpp"
#include "hefesto/ops/net/endpoints.hpp"

namespace app = hefesto::app;
namespace net = hefesto::ops::net;

#define ENDPOINT_TAGS "[cap:hefesto-product-operations][req:Operations endpoints and offline operation]"
#define LIMIT_TAGS "[cap:hefesto-product-operations][req:Operations input limits]"

namespace {

bool refused(std::string_view url, bool test) {
  const auto status = net::validate_endpoint(url, test);
  return !status.ok() && status.error().code == net::codes::kEndpointRefused;
}

}  // namespace

TEST_CASE("every CI and source build has empty compiled endpoints", ENDPOINT_TAGS) {
  // Release builds set HEFESTO_OPS_CRASH_URL, HEFESTO_OPS_TELEMETRY_URL and
  // HEFESTO_UPDATE_FEED_URL; no test build may (nothing leaves CI).
  const auto compiled = net::compiled_endpoints();
  CHECK(compiled.crash.empty());
  CHECK(compiled.telemetry.empty());
  CHECK(compiled.update_feed.empty());
  app::SettingsStack stack;
  CHECK(net::effective_endpoint(stack, hefesto::ops::consent::kUpdateFeed).empty());
  stack.set(app::SettingLayer::user, hefesto::ops::consent::kUpdateFeed, "https://127.0.0.1:8443/feed");
  stack.set(app::SettingLayer::project, hefesto::ops::consent::kCrashEndpoint, "https://example.com/c");
  CHECK(net::effective_endpoint(stack, hefesto::ops::consent::kUpdateFeed) == "https://127.0.0.1:8443/feed");
  CHECK(net::effective_endpoint(stack, hefesto::ops::consent::kCrashEndpoint).empty());  // project ignored
}

TEST_CASE("test builds are configured with HEFESTO_OPS_TEST", ENDPOINT_TAGS) {
#if defined(HEFESTO_OPS_TEST_KEYS_ON)
  CHECK(net::test_build());  // the test presets turn both options on
#else
  SUCCEED("configured without the test presets");
#endif
}

TEST_CASE("Test build refuses a remote host", ENDPOINT_TAGS) {
  // A test build refuses https://example.com/ before any connection.
  CHECK(refused("https://example.com/", true));
  CHECK(refused("https://10.0.0.1/", true));
  CHECK_FALSE(refused("https://127.0.0.1:8443/crash", true));
  CHECK_FALSE(refused("http://localhost:9000/feed", true));
  CHECK_FALSE(refused("http://[::1]:9000/feed", true));
  CHECK_FALSE(refused("http://[::1]/feed", true));
  // Regression (review of PR #189, finding 13): text after the bracket was
  // not checked, so this host passed as loopback.
  CHECK(refused("http://[::1]evil.example/", true));
  CHECK(refused("https://[::1].evil.example:443/", true));
  // A release build accepts the remote https host.
  CHECK_FALSE(refused("https://example.com/", false));
}

TEST_CASE("endpoint URLs are https of at most 2048 bytes without user information", LIMIT_TAGS) {
  CHECK(net::validate_endpoint("", false).ok());  // empty: send nothing
  CHECK(refused("http://example.com/", false));
  CHECK(refused("ftp://example.com/", false));
  CHECK(refused("https://user:pw@example.com/", false));
  CHECK(refused("https:///path", false));
  CHECK(refused("https://exa mple.com/", false));
  const std::string prefix = "https://example.com/";
  const std::string at_limit = prefix + std::string(net::kEndpointUrlLimit - prefix.size(), 'a');
  CHECK_FALSE(refused(at_limit, false));
  const auto over = net::validate_endpoint(at_limit + "a", false);
  REQUIRE_FALSE(over.ok());
  CHECK(over.error().text.find("2048") != std::string::npos);  // names the limit
}

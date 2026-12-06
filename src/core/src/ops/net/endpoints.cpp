// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: NET (endpoints and the URL policy by the round-1 core workstream).

#include "hefesto/ops/net/endpoints.hpp"

#include <algorithm>
#include <string>

#include "hefesto/ops/net/codes.hpp"

namespace hefesto::ops::net {

namespace {

#include "hefesto_ops_endpoints.inc"

diag::Status refused(std::string_view url, std::string_view why) {
  const std::string shown = url.size() > 80 ? std::string{url.substr(0, 80)} + "..." : std::string{url};
  return diag::make(codes::kEndpointRefused, "endpoint '" + shown + "' refused: " + std::string{why});
}

bool is_loopback(std::string_view host) {
  return host == "127.0.0.1" || host == "[::1]" || host == "localhost";
}

// The host of an authority `[userinfo@]host[:port]`, IPv6 literals kept in
// brackets; empty when anything but `:port` follows the closing bracket.
std::string_view host_of(std::string_view authority) {
  if (authority.starts_with('[')) {
    const auto close = authority.find(']');
    if (close == std::string_view::npos) {
      return {};
    }
    const std::string_view after = authority.substr(close + 1);
    return after.empty() || after.starts_with(':') ? authority.substr(0, close + 1) : std::string_view{};
  }
  return authority.substr(0, authority.find(':'));
}

bool has_control_or_space(std::string_view url) {
  return std::any_of(url.begin(), url.end(), [](char c) {
    const auto byte = static_cast<unsigned char>(c);
    return byte <= 0x20 || byte == 0x7F;
  });
}

}  // namespace

CompiledEndpoints compiled_endpoints() noexcept {
  return CompiledEndpoints{kCompiledCrashUrl, kCompiledTelemetryUrl, kCompiledUpdateFeedUrl};
}

bool test_build() noexcept {
  return kOpsTestBuild;
}

diag::Status validate_endpoint(std::string_view url, bool test) {
  if (url.empty()) {
    return diag::Done{};
  }
  if (url.size() > kEndpointUrlLimit) {
    return refused(url, "longer than the 2048-byte limit");
  }
  if (has_control_or_space(url)) {
    return refused(url, "contains a space or control character");
  }
  std::string_view rest;
  if (url.starts_with("https://")) {
    rest = url.substr(8);
  } else if (test && url.starts_with("http://")) {
    rest = url.substr(7);
  } else {
    return refused(url, "not an https URL");
  }
  const std::string_view authority = rest.substr(0, rest.find_first_of("/?#"));
  if (authority.find('@') != std::string_view::npos) {
    return refused(url, "contains user information");
  }
  const std::string_view host = host_of(authority);
  if (host.empty()) {
    return refused(url, "has no host");
  }
  if (test && !is_loopback(host)) {
    return refused(url, "a test build accepts only a loopback host");
  }
  return diag::Done{};
}

std::string effective_endpoint(const app::SettingsStack& settings, std::string_view key) {
  if (auto user = settings.value_in(app::SettingLayer::user, key)) {
    return std::move(*user);
  }
  const auto compiled = compiled_endpoints();
  if (key == "ops.crash-endpoint") {
    return std::string{compiled.crash};
  }
  if (key == "ops.telemetry-endpoint") {
    return std::string{compiled.telemetry};
  }
  return key == "updates.feed-url" ? std::string{compiled.update_feed} : std::string{};
}

}  // namespace hefesto::ops::net

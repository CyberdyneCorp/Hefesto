// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: CONSENT.

#include "hefesto/ops/consent/keys.hpp"

#include <array>

namespace hefesto::ops::consent {

namespace {

constexpr std::array<std::string_view, 3> kCrashValues = {"ask", "always", "never"};
constexpr std::array<std::string_view, 2> kOffOn = {"off", "on"};
constexpr std::array<std::string_view, 2> kChannelValues = {"stable", "beta"};

constexpr std::array<KeyInfo, 7> kKeys = {
    KeyInfo{kCrashReports, kCrashValues, "ask"},
    KeyInfo{kTelemetry, kOffOn, "off"},
    KeyInfo{kUpdateCheck, kOffOn, "on"},
    KeyInfo{kUpdateChannel, kChannelValues, "stable"},
    KeyInfo{kCrashEndpoint, {}, ""},
    KeyInfo{kTelemetryEndpoint, {}, ""},
    KeyInfo{kUpdateFeed, {}, ""},
};

}  // namespace

std::span<const KeyInfo> operations_keys() noexcept {
  return kKeys;
}

const KeyInfo* find_key(std::string_view name) noexcept {
  for (const auto& key : kKeys) {
    if (key.name == name) {
      return &key;
    }
  }
  return nullptr;
}

bool excluded_from_sync(std::string_view name) noexcept {
  return find_key(name) != nullptr;
}

}  // namespace hefesto::ops::consent

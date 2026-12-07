// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Manifest texts shared by the manifest, registry and CLI tests.
// Owner: MANIFEST.

#pragma once

#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace hefesto::plugin::test {

/// The example of the spec's "Manifest format" requirement.
inline constexpr std::string_view kSpecExample = R"({
  "schema": 1,
  "id": "org.example.viafix",
  "name": "Via Fixer",
  "version": "1.2.0",
  "prefix": "viafix",
  "kind": "native",
  "api": {"major": 1, "minorMin": 2},
  "hefesto": "^1.4.0",
  "platforms": ["linux-x86_64", "macos-arm64"],
  "entry": {"linux-x86_64": "bin/linux-x86_64/libviafix.so",
            "macos-arm64": "bin/macos-arm64/libviafix.dylib"},
  "provides": ["command", "check", "panel"],
  "permissions": ["layout.read", "layout.write", "ui.panel"],
  "dependencies": [{"id": "org.example.geomkit", "version": "^2.0.0"}],
  "license": "Apache-2.0",
  "authors": ["Example Corp"],
  "homepage": "https://example.org/viafix"
})";

/// A minimal valid native manifest for every platform, as a JSON value the
/// tests modify.
inline nlohmann::ordered_json minimal_manifest(std::string_view id = "org.example.hello",
                                               std::string_view version = "1.0.0",
                                               std::string_view prefix = "hello") {
  nlohmann::ordered_json m;
  m["schema"] = 1;
  m["id"] = id;
  m["name"] = "Hello";
  m["version"] = version;
  m["prefix"] = prefix;
  m["kind"] = "native";
  m["api"] = {{"major", 1}, {"minorMin", 0}};
  m["platforms"] = {"linux-x86_64", "linux-aarch64", "macos-arm64"};
  m["entry"] = {{"linux-x86_64", "bin/linux-x86_64/libhello.so"},
                {"linux-aarch64", "bin/linux-aarch64/libhello.so"},
                {"macos-arm64", "bin/macos-arm64/libhello.dylib"}};
  m["provides"] = {"command"};
  m["permissions"] = nlohmann::ordered_json::array();
  m["license"] = "Apache-2.0";
  return m;
}

}  // namespace hefesto::plugin::test

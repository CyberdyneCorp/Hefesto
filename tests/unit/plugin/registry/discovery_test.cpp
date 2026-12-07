// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The standard plugin roots and the app-data directory (capability
// plugin-packaging-and-distribution, Requirement "Discovery locations";
// plugin-security-and-platforms, Requirement "Grant and state store").
// Owner: LOADER.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "hefesto/plugin/registry/discovery.hpp"

namespace {

namespace registry = hefesto::plugin::registry;
using registry::HostKind;
using registry::RootKind;

bool has_system(const std::vector<registry::Root>& roots) {
  return std::any_of(roots.begin(), roots.end(), [](const registry::Root& r) { return r.kind == RootKind::system; });
}

}  // namespace

TEST_CASE("hefesto-cli does not scan the desktop-only system roots",
          "[cap:plugin-packaging-and-distribution][req:Discovery locations]") {
  // Regression: hefesto-cli and its argv mode scanned /usr/share/hefesto/plugins,
  // /usr/local/share/hefesto/plugins and /Library/Application Support/Hefesto/Plugins.
  for (const std::string platform : {"linux-x86_64", "macos-arm64"}) {
    INFO(platform);
    const auto desktop = registry::standard_roots(platform, "/home/u", "", HostKind::desktop);
    const auto cli = registry::standard_roots(platform, "/home/u", "", HostKind::cli);
    CHECK(has_system(desktop));
    CHECK_FALSE(has_system(cli));
    REQUIRE(cli.size() == 1);
    CHECK(cli[0].kind == RootKind::user);
    CHECK(cli[0].path == desktop[0].path);
  }
}

TEST_CASE("Standard user roots and the app-data directory", "[cap:plugin-packaging-and-distribution][req:Discovery locations]") {
  CHECK(registry::standard_roots("linux-x86_64", "/home/u", "")[0].path == "/home/u/.local/share/hefesto/plugins");
  CHECK(registry::standard_roots("linux-x86_64", "/home/u", "/x")[0].path == "/x/hefesto/plugins");
  CHECK(registry::standard_roots("macos-arm64", "/Users/u", "")[0].path ==
        "/Users/u/Library/Application Support/Hefesto/Plugins");
  CHECK(registry::app_data_dir("linux-x86_64", "/home/u", "") == "/home/u/.local/share/hefesto");
  CHECK(registry::app_data_dir("linux-x86_64", "/home/u", "/x") == "/x/hefesto");
  CHECK(registry::app_data_dir("macos-arm64", "/Users/u", "") == "/Users/u/Library/Application Support/Hefesto");
  CHECK(registry::app_data_dir("ipados-arm64", "/c", "") == "/c/Library/Application Support");
  CHECK(registry::app_data_dir("windows-x86_64", "/c", "").empty());
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --check-updates` on the manifests of tests/data/ops/manifests
// signed by tools/ops/sign_manifest.py, verified with the real Ed25519
// service that hefesto-cli installs at start-up (capability
// hefesto-product-operations "Update manifest and verification";
// openspec/changes/m13-operations tasks.md 3.4, 8.4). Needs src/platform_crypto
// and HEFESTO_OPS_TEST_KEYS=ON; never downloads or connects.
//
// Owner: UPDATE.

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>

#include "app.hpp"
#include "hefesto/ops/ports.hpp"
#include "hefesto/platform_ops/services.hpp"

#define UPDATE_TAGS "[cap:hefesto-product-operations][req:Update manifest and verification]"

#if defined(HEFESTO_OPS_HAVE_PLATFORM_CRYPTO) && defined(HEFESTO_OPS_TEST_KEYS_ON)

namespace {

struct Run {
  int status = 0;
  std::string out;
  std::string err;
};

std::string slurp(std::FILE* f) {
  std::string text;
  std::rewind(f);
  char buffer[4096];
  std::size_t n = 0;
  while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) {
    text.append(buffer, n);
  }
  return text;
}

Run check(const std::string& manifest) {
  const std::string path = std::string{HEFESTO_TEST_DATA_DIR} + "/manifests/" + manifest;
  const std::vector<std::string_view> args = {"--check-updates", path};
  std::FILE* out = std::tmpfile();
  std::FILE* err = std::tmpfile();
  const int status = hefesto::cli::run(args, out, err);
  Run r{status, slurp(out), slurp(err)};
  std::fclose(out);
  std::fclose(err);
  return r;
}

}  // namespace

TEST_CASE("hefesto-cli --check-updates verifies script-signed manifests with the real Ed25519 service", UPDATE_TAGS) {
  const auto root = std::filesystem::temp_directory_path() / ("hefesto-ops-real-" + std::to_string(::getpid()));
  std::filesystem::remove_all(root);
  ::setenv("HEFESTO_STATE_DIR", root.c_str(), 1);
  const auto saved = hefesto::ops::crypto_port();
  hefesto::platform_ops::install_crypto_port();
  hefesto::platform_ops::install_system_probe();
  REQUIRE(hefesto::ops::crypto_port().available());
  Run r = check("stable.json");
  CHECK(r.status == 0);
  CHECK(r.out.find("update available: 1.2.0") == 0);
  r = check("stable-altered.json");
  CHECK(r.status == 1);
  CHECK(r.err.find("OPS-UPDATE-004") != std::string::npos);
  r = check("stable-old.json");
  CHECK(r.status == 1);
  CHECK(r.err.find("OPS-UPDATE-009") != std::string::npos);
  r = check("beta.json");  // the stable channel is configured
  CHECK(r.status == 1);
  CHECK(r.err.find("OPS-UPDATE-015") != std::string::npos);
  hefesto::ops::set_crypto_port(saved);
  ::unsetenv("HEFESTO_STATE_DIR");
  std::filesystem::remove_all(root);
}

#endif

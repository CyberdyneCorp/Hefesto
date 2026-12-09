// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --check-updates` and the `updates` command (capability
// hefesto-product-operations "Update manifest and verification", "Desktop
// update channels"; openspec/changes/m13-operations tasks.md 8.4) on local
// manifests and a temporary state folder: nothing is downloaded and no
// connection is opened. The manifests are signed for the TEST ONLY key id
// with the fake crypto service (support/doubles.hpp), so the flow runs in
// builds without src/platform_crypto; the script-signed manifests are
// checked with the real service in update/manifest_test.cpp.
//
// Owner: UPDATE.

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>

#include "app.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/ops/ports.hpp"
#include "hefesto/ops/update/manifest.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/platform_ops/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "support/doubles.hpp"

namespace cli = hefesto::cli;
namespace cmd = hefesto::cmd;
namespace ops = hefesto::ops;

#define UPDATE_TAGS "[cap:hefesto-product-operations][req:Update manifest and verification]"
#define CHANNEL_TAGS "[cap:hefesto-product-operations][req:Desktop update channels]"

namespace {

using Args = std::vector<std::string_view>;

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

struct Run {
  int status = 0;
  std::string out;
  std::string err;
};

Run run_cli(const Args& args) {
  std::FILE* out = std::tmpfile();
  std::FILE* err = std::tmpfile();
  REQUIRE(out != nullptr);
  REQUIRE(err != nullptr);
  const int status = cli::run(args, out, err);
  Run r{status, slurp(out), slurp(err)};
  std::fclose(out);
  std::fclose(err);
  return r;
}

std::string read_data(const std::string& name) {
  std::ifstream in(std::string{HEFESTO_TEST_DATA_DIR} + "/manifests/" + name, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

/// A temporary state folder, the fake crypto service and the system probe.
struct Fixture {
  std::filesystem::path root;
  ops::CryptoPort saved = ops::crypto_port();
  Fixture() {
    root = std::filesystem::temp_directory_path() / ("hefesto-ops-updates-" + std::to_string(::getpid()));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    ::setenv("HEFESTO_STATE_DIR", (root / "state").c_str(), 1);
    ops::set_crypto_port(ops::test::fake_crypto());
    hefesto::platform_ops::install_system_probe();
  }
  ~Fixture() {
    ops::set_crypto_port(saved);
    ::unsetenv("HEFESTO_STATE_DIR");
    std::filesystem::remove_all(root);
  }
  Fixture(const Fixture&) = delete;
  Fixture& operator=(const Fixture&) = delete;

  /// Writes `text` and its fake signature for the test key; returns the path.
  std::string write_signed(const std::string& name, const std::string& text) const {
    const auto ring = hefesto::ops::update::builtin_key_ring();
    const auto* key = ring.find("hefesto-test-ed25519");
    REQUIRE(key != nullptr);
    const auto path = root / name;
    std::ofstream(path, std::ios::binary) << text;
    std::ofstream(path.string() + ".sig", std::ios::binary)
        << ops::test::fake_signature_line(key->id, key->key, text);
    return path.string();
  }
};

}  // namespace

#if defined(HEFESTO_OPS_TEST_KEYS_ON)

TEST_CASE("hefesto-cli --check-updates offers a newer signed version and downloads nothing", UPDATE_TAGS) {
  const Fixture f;
  const std::string stable = f.write_signed("stable.json", read_data("stable.json"));
  const Run r = run_cli({"--check-updates", stable});
  CHECK(r.status == 0);
  CHECK(r.out.find("update available: 1.2.0 published 2026-12-01T00:00:00Z") == 0);
  CHECK(r.out.find("nothing downloaded") != std::string::npos);
  // The verified manifest was accepted for its channel.
  std::ifstream state(f.root / "state" / "ops" / "update-state.json");
  std::stringstream text;
  text << state.rdbuf();
  CHECK(text.str().find("\"stable\":\"2026-12-01T00:00:00Z\"") != std::string::npos);
  // An older manifest of the same channel is now refused (freeze).
  const std::string old = f.write_signed("stable-old.json", read_data("stable-old.json"));
  const Run frozen = run_cli({"--check-updates", old});
  CHECK(frozen.status == 1);
  CHECK(frozen.err.find("OPS-UPDATE-009") != std::string::npos);
}

TEST_CASE("hefesto-cli --check-updates refuses a manifest altered after signing", UPDATE_TAGS) {
  const Fixture f;
  const std::string stable = f.write_signed("stable.json", read_data("stable.json"));
  std::string altered = read_data("stable.json");
  altered.replace(altered.find("1.2.0"), 5, "1.3.0");
  std::ofstream(stable, std::ios::binary) << altered;  // the signature stays the original's
  const Run r = run_cli({"--check-updates", stable});
  CHECK(r.status == 1);
  CHECK(r.err.find("OPS-UPDATE-004") != std::string::npos);
  CHECK(r.out.empty());
  CHECK_FALSE(std::filesystem::exists(f.root / "state" / "ops" / "update-state.json"));
}

#endif

TEST_CASE("hefesto-cli --check-updates without a manifest sends nothing when no feed is set", UPDATE_TAGS) {
  const Fixture f;
  const Run r = run_cli({"--check-updates"});
  CHECK(r.status == 1);
  CHECK(r.err.find("OPS-NET-002") != std::string::npos);
  const Run missing = run_cli({"--check-updates", (f.root / "none.json").string()});
  CHECK(missing.status == 1);
  CHECK(missing.err.find("OPS-UPDATE-013") != std::string::npos);
}

TEST_CASE("updates status and updates channel read and set the user preference", CHANNEL_TAGS) {
  const Fixture f;
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  REQUIRE(cmd::register_all_commands(registry));
  cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  const auto run = [&](std::vector<std::string> args) {
    cmd::Invocation invocation;
    invocation.name = "updates";
    invocation.args = std::move(args);
    invocation.origin = cmd::Origin::gui;  // the Settings > Privacy & Updates pane
    return dispatcher.execute(invocation);
  };
  const auto status = run({"status"});
  REQUIRE(status.ok());
  CHECK(status.value.to_string() ==
        "channel stable (default)\nchecks on (default)\nfeed none\nlast accepted stable none\nlast accepted beta none");
  const auto set = run({"channel", "beta"});
  REQUIRE(set.ok());
  CHECK(set.value.to_string() == "beta");
  CHECK(run({"channel"}).value.to_string() == "beta");  // read back from the preferences file
  CHECK_FALSE(run({"channel", "nightly"}).ok());
  CHECK_FALSE(run({"frobnicate"}).ok());
}

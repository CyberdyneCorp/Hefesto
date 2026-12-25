// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The native requirements of simulation-engine-embedding that hold on
// Linux and macOS, checked against the real build (HEFESTO_BUILD_NGSPICE=ON):
// the pinned engine library and its version, the build and license manifest,
// the static OSDI registry and the result consistency of one machine.
// The iPadOS-only requirements ("In-process execution on iPadOS", "No
// runtime loading of executable code on iPadOS") are deferred to M14
// (decision R11-DEC-1, scripts/check_requirement_coverage.py).
//
// Owner: HOUSEKEEPING (m9-lvs-simulation round 11).

#include <catch2/catch_test_macros.hpp>

#include <dlfcn.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <nlohmann/json.hpp>

#include "abi/hefesto_engine_v1.h"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/sim/engine/job_manager.hpp"
#include "worker_fixture.hpp"

using hefesto::test::Recorder;
using hefesto::test::TempDir;
using hefesto::test::WorkerOptions;
namespace sim = hefesto::sim;
using nlohmann::json;

namespace {

json read_json(const char* path) {
  std::ifstream in{path};
  REQUIRE(in.good());
  return json::parse(in);
}

/// `<release>-hefesto<level>` of third_party/ngspice/pin.json.
std::string pinned_version() {
  const json pin = read_json(HEFESTO_NGSPICE_PIN);
  return pin.at("release").get<std::string>() + "-hefesto" + std::to_string(pin.at("hefesto_level").get<int>());
}

/// The version string the adapter plugin exports, read without creating an
/// engine instance in this process.
std::string adapter_version() {
  void* handle = dlopen(HEFESTO_NGSPICE_ADAPTER, RTLD_NOW | RTLD_LOCAL);
  INFO((handle == nullptr ? std::string{dlerror()} : std::string{}));
  REQUIRE(handle != nullptr);
  auto entry = reinterpret_cast<hefesto_engine_entry_fn>(dlsym(handle, "hefesto_engine_v1"));
  REQUIRE(entry != nullptr);
  const hefesto_engine_api* api = entry();
  REQUIRE(api != nullptr);
  REQUIRE(api->engine_version != nullptr);
  std::string version{api->engine_version};
  dlclose(handle);
  return version;
}

/// The value after `key` in the flat key/value list of `sim engine`.
std::string sim_engine_value(std::string_view key) {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  REQUIRE(hefesto::cmd::register_all_commands(registry));
  hefesto::cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  dispatcher.set_editor(&editor);
  editor.sim.engine = sim::EngineStatus::available;
  hefesto::cmd::Invocation invocation;
  invocation.name = "sim";
  invocation.args = {"engine"};
  invocation.origin = hefesto::cmd::Origin::script;
  const auto result = dispatcher.execute(invocation);
  REQUIRE(result.ok());
  const auto* list_ptr = std::get_if<hefesto::cmd::Value::List>(&result.value.data());
  REQUIRE(list_ptr != nullptr);
  const auto& list = *list_ptr;
  for (std::size_t i = 0; i + 1 < list.size(); i += 2) {
    if (list[i].to_string() == key) {
      return list[i + 1].to_string();
    }
  }
  FAIL("sim engine has no " << key);
  return {};
}

WorkerOptions real(const TempDir& job) {
  WorkerOptions options;  // no --adapter: the plugin next to hefesto-simd
  options.job_dir = job.path().string();
  return options;
}

std::unique_ptr<sim::Engine> start(hefesto::cli::PosixWorkerHost& host, const WorkerOptions& options,
                                   Recorder& recorder) {
  auto engine = hefesto::test::start_worker(host, options);
  REQUIRE(engine.ok());
  engine.value()->set_callbacks(recorder.callbacks());
  return std::move(engine).value();
}

const sim::Vector* find(const std::vector<sim::Vector>& vectors, const std::string& name) {
  const auto it = std::find_if(vectors.begin(), vectors.end(), [&](const sim::Vector& v) { return v.name == name; });
  return it == vectors.end() ? nullptr : &*it;
}

const std::vector<std::string> kDivider{"* divider", "V1 in 0 1.8", "R1 in out 1k", "R2 out 0 2k", ".op", ".end"};

/// The spec's voltage tolerance of "Cross-platform result consistency".
bool voltages_agree(double a, double b) {
  return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= 1e-3 * std::max(std::abs(a), std::abs(b)) + 1e-4;
}

std::vector<std::string> component_names(const json& manifest) {
  std::vector<std::string> names;
  for (const json& row : manifest.at("licenses")) {
    names.push_back(row.at("component").get<std::string>());
  }
  return names;
}

bool has(const std::vector<std::string>& names, std::string_view name) {
  return std::find(names.begin(), names.end(), name) != names.end();
}

bool mentions(const std::vector<std::string>& names, std::string_view text) {
  return std::any_of(names.begin(), names.end(), [&](const std::string& n) {
    std::string lower = n;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
    return lower.find(text) != std::string::npos;
  });
}

}  // namespace

// --- ngspice embedded as a library ---

TEST_CASE("Pinned engine library: the adapter, sim engine and the pin agree on <release>-hefesto<level>",
          "[cap:simulation-engine-embedding][req:ngspice embedded as a library]") {
  const std::string version = pinned_version();
  CHECK(version.starts_with("47-hefesto"));
  CHECK(adapter_version() == "ngspice " + version);
  CHECK(sim_engine_value("version") == version);
  CHECK(sim_engine_value("mode") == "worker");
}

TEST_CASE("Pinned engine library: the pin names ngspice-47 and the shared library carries its release",
          "[cap:simulation-engine-embedding][req:ngspice embedded as a library]") {
  const json pin = read_json(HEFESTO_NGSPICE_PIN);
  CHECK(pin.at("tag") == "ngspice-47");
  CHECK(pin.at("commit") == "a80f6e3e95d51534905b1f23410a951802666656");
  CHECK(pin.at("archive").at("sha256").get<std::string>().size() == 64);
  const json manifest = read_json(HEFESTO_NGSPICE_MANIFEST);
  CHECK(manifest.at("source").at("tag") == "ngspice-47");
  CHECK(manifest.at("source").at("commit") == pin.at("commit"));
  CHECK(manifest.at("configure").at("build").get<std::string>().find("CMake") != std::string::npos);
  const std::string library = std::filesystem::path{HEFESTO_NGSPICE_LIBRARY}.filename().string();
  CHECK(library.starts_with("libngspice-hefesto"));
#if defined(__APPLE__)
  CHECK(library == "libngspice-hefesto.47.dylib");
#else
  CHECK(library == "libngspice-hefesto.so.47");
#endif
}

TEST_CASE("No system ngspice: a divider runs in the worker with the built engine only",
          "[cap:simulation-engine-embedding][req:ngspice embedded as a library]") {
  const TempDir job{"ng-native-lib"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  const std::vector<sim::Vector> vectors = hefesto::test::run_job(*engine, recorder, kDivider);
  const sim::Vector* out = find(vectors, "out");
  REQUIRE(out != nullptr);
  REQUIRE(out->real.size() == 1);
  CHECK(voltages_agree(out->real.front(), 1.2));
}

// --- ngspice build configuration and license hygiene ---

TEST_CASE("License manifest: every linked ngspice part with its license, nothing GPL",
          "[cap:simulation-engine-embedding][req:ngspice build configuration and license hygiene]") {
  const json manifest = read_json(HEFESTO_NGSPICE_MANIFEST);
  const std::vector<std::string> names = component_names(manifest);
  for (const char* part : {"ngspice", "KLU", "AMD", "COLAMD", "BTF", "SuiteSparse_config", "numparam", "OSDI",
                           "sparse", "XSPICE code models"}) {
    INFO(part);
    CHECK(has(names, part));
  }
  CHECK_FALSE(mentions(names, "fftw"));
  CHECK_FALSE(mentions(names, "readline"));
  CHECK(manifest.at("license_check").at("gpl_files").empty());
  for (const json& row : manifest.at("licenses")) {
    INFO(row.at("component").get<std::string>());
    const std::string license = row.at("license").get<std::string>();
    CHECK_FALSE(license.empty());
    const bool gpl_only = license.find("GPL") != std::string::npos && license.find("LGPL") == std::string::npos;
    CHECK_FALSE(gpl_only);
  }
  const json excluded = manifest.at("code_models").at("excluded");
  CHECK(excluded.contains("table"));
  CHECK(excluded.contains("digital/d_process"));
  CHECK(excluded.contains("digital/d_cosim"));
}

TEST_CASE("License manifest: the SuiteSparse parts carry per-file SPDX licenses",
          "[cap:simulation-engine-embedding][req:ngspice build configuration and license hygiene]") {
  const json manifest = read_json(HEFESTO_NGSPICE_MANIFEST);
  const std::set<std::string> per_file{"KLU", "AMD", "COLAMD", "BTF", "SuiteSparse_config"};
  int seen = 0;
  for (const json& row : manifest.at("licenses")) {
    if (per_file.count(row.at("component").get<std::string>()) == 0) {
      continue;
    }
    ++seen;
    INFO(row.at("component").get<std::string>());
    REQUIRE(row.contains("file_licenses"));
    CHECK(row.at("file_licenses").size() == row.at("files").size());
  }
  CHECK(seen == 5);
}

TEST_CASE("Build manifest: the Hefesto patches include the seeding, deterministic-init and stat-param patches",
          "[cap:simulation-engine-embedding][req:ngspice build configuration and license hygiene]") {
  const json manifest = read_json(HEFESTO_NGSPICE_MANIFEST);
  std::vector<std::string> patches;
  for (const json& patch : manifest.at("patches")) {
    patches.push_back(patch.at("file").get<std::string>());
  }
  CHECK(has(patches, "0003-portable-seeding.patch"));
  CHECK(has(patches, "0004-deterministic-initialisation.patch"));
  CHECK(has(patches, "0005-stat-param-once-per-load.patch"));
  CHECK(has(patches, "0001-static-osdi-registry.patch"));
  CHECK(has(patches, "0002-static-code-model-registration.patch"));
  CHECK(manifest.at("configure").at("openmp") == false);
}

// --- OSDI compact models ---

TEST_CASE("Static OSDI registry: a module that is not built in fails with the spec's message",
          "[cap:simulation-engine-embedding][req:OSDI compact models]") {
  const TempDir job{"ng-native-osdi"};
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  const auto engine = start(host, real(job), recorder);
  sim::LoadOptions options;
  options.init_commands = {"set hefesto_osdi_static_only", "osdi /nonexistent/not_built_in.osdi"};
  (void)engine->load(kDivider, options);
  const std::vector<std::string> lines = recorder.output();
  INFO(lines.size() << " output lines");
  CHECK(std::any_of(lines.begin(), lines.end(), [](const std::string& l) {
    return l.find("OSDI model 'not_built_in' is not built into this app") != std::string::npos;
  }));
  CHECK(std::none_of(lines.begin(), lines.end(),
                     [](const std::string& l) { return l.find("No such file or directory") != std::string::npos; }));
}

// --- Cross-platform result consistency ---

TEST_CASE("Result consistency: the divider is bit-identical in two fresh workers and 1.2 V within tolerance",
          "[cap:simulation-engine-embedding][req:Cross-platform result consistency]") {
  const TempDir job{"ng-native-xplat"};
  hefesto::cli::PosixWorkerHost host;
  std::vector<double> values;
  for (int i = 0; i < 2; ++i) {
    Recorder recorder;
    const auto engine = start(host, real(job), recorder);
    const std::vector<sim::Vector> vectors = hefesto::test::run_job(*engine, recorder, kDivider);
    const sim::Vector* out = find(vectors, "out");
    REQUIRE(out != nullptr);
    REQUIRE(out->real.size() == 1);
    values.push_back(out->real.front());
  }
  CHECK(values[0] == values[1]);  // bit for bit on one machine
  CHECK(voltages_agree(values[0], 1.2));
}

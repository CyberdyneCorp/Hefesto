// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugins in hefesto-cli (m13-plugins tasks 6.5-6.7): the plugin flags,
// "Development root without permissions" end to end, the `plugin` argv
// mode, and PLUGIN-SEC-06 (a library planted on LD_LIBRARY_PATH /
// DYLD_LIBRARY_PATH is never mapped) with real libraries built for the test.
// Owner: LOADER.

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/loader/codes.hpp"
#include "hefesto/plugin/loader/native_loader.hpp"
#include "hefesto/plugin/perm/state_store.hpp"
#include "options.hpp"
#include "plugin_loader_posix.hpp"
#include "plugin_mode.hpp"

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <link.h>
#endif

using namespace hefesto;
namespace fs = std::filesystem;

namespace {

constexpr const char* kHeadless = "[cap:plugin-api][req:Plugins in headless runs]";
constexpr const char* kGrants = "[cap:plugin-security-and-platforms][req:Grant and state store]";
constexpr const char* kHardening = "[cap:plugin-security-and-platforms][req:Native plugin hardening on desktop]";
constexpr const char* kDeps = "[cap:plugin-security-and-platforms][req:Native library dependency resolution]";
constexpr const char* kCommandLine = "[cap:plugin-packaging-and-distribution][req:Plugin command]";

std::string slurp(std::FILE* f) {
  std::rewind(f);
  std::string text;
  char buffer[4096];
  std::size_t n = 0;
  while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) {
    text.append(buffer, n);
  }
  return text;
}

struct Run {
  int status;
  std::string out;
  std::string err;
};

Run run_cli(const std::vector<std::string>& words) {
  std::vector<std::string_view> args(words.begin(), words.end());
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

class ScratchDir {
 public:
  ScratchDir() {
    std::random_device rd;
    path_ = fs::temp_directory_path() / ("hefesto-plugin-cli-test-" + std::to_string(rd()));
    fs::create_directories(path_);
    path_ = fs::canonical(path_);
  }
  ScratchDir(const ScratchDir&) = delete;
  ScratchDir& operator=(const ScratchDir&) = delete;
  ~ScratchDir() {
    std::error_code ec;
    fs::remove_all(path_, ec);
  }
  [[nodiscard]] const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

void write_file(const fs::path& p, const std::string& text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}

std::string hello_manifest(const std::string& permissions) {
  return R"({"schema": 1, "id": "org.example.hello", "name": "Hello", "version": "1.0.0", "prefix": "hello",
  "kind": "native", "api": {"major": 1, "minorMin": 0},
  "platforms": ["linux-x86_64", "linux-aarch64", "macos-arm64"],
  "entry": {"linux-x86_64": "bin/linux-x86_64/libhello.so", "linux-aarch64": "bin/linux-aarch64/libhello.so",
            "macos-arm64": "bin/macos-arm64/libhello.dylib"},
  "provides": ["command"], "permissions": [)" +
         permissions + R"(], "license": "Apache-2.0"})";
}

cli::ParsedArgs parse(const std::vector<std::string>& words) {
  std::vector<std::string_view> args(words.begin(), words.end());
  return cli::parse_args(args);
}

}  // namespace

TEST_CASE("the plugin flags are parsed", kHeadless) {
  const auto p = parse({"--no-plugins", "--plugin", "org.example.viafix@^1.2.0", "--plugin=org.example.geomkit",
                        "--plugin-path", "/a", "--plugin-path=/b", "--developer-mode", "--safe-mode",
                        "--yes-permissions", "layout.read,layout.write", "-c", "echo"});
  REQUIRE_FALSE(p.error);
  const auto& o = p.options.plugins;
  CHECK(o.no_plugins);
  CHECK(o.developer_mode);
  CHECK(o.safe_mode);
  CHECK(o.only == std::vector<std::string>{"org.example.viafix@^1.2.0", "org.example.geomkit"});
  CHECK(o.paths == std::vector<fs::path>{"/a", "/b"});
  REQUIRE(o.yes_permissions);
  CHECK(*o.yes_permissions == std::vector<std::string>{"layout.read", "layout.write"});
  const auto policy = cli::runtime_options(o);
  REQUIRE(policy.ok());
  CHECK_FALSE(policy.value().plugins);
  REQUIRE(policy.value().only.size() == 2);
  CHECK(policy.value().only[0].range_text == "^1.2.0");
}

TEST_CASE("a bad --plugin value is a usage error", kHeadless) {
  CHECK(parse({"--plugin", "Not An Id"}).error);
  CHECK(parse({"--plugin", "org.example.viafix@1.x"}).error);
  CHECK(parse({"--plugin"}).error);
  const auto r = run_cli({"--plugin", "org.example.viafix@nope", "-c", "echo hi"});
  CHECK(r.status == cli::kExitUsage);
}

TEST_CASE("Development root without permissions", kGrants) {
  ScratchDir dir;
  write_file(dir.path() / "plugins" / "org.example.hello" / "1.0.0" / "plugin.json", hello_manifest("\"layout.read\""));
  const auto r = run_cli({"--no-log", "--developer-mode", "--plugin-path", (dir.path() / "plugins").string(), "-c",
                          "hello::greet -name ada"});
  CHECK(r.status == cli::kExitFailure);
  CHECK(r.err.find("PLUGIN-SEC-004") != std::string::npos);
  CHECK(r.err.find("layout.read") != std::string::npos);
  CHECK(r.err.find("hello::greet") != std::string::npos);  // the unknown-command error names it
}

TEST_CASE("Flags --safe-mode and --no-plugins load no plugin from hefesto-cli", kHardening) {
  ScratchDir dir;
  write_file(dir.path() / "plugins" / "org.example.hello" / "1.0.0" / "plugin.json", hello_manifest(""));
  for (const std::string flag : {"--safe-mode", "--no-plugins"}) {
    INFO(flag);
    const auto r = run_cli({"--no-log", "--developer-mode", flag, "--plugin-path", (dir.path() / "plugins").string(),
                            "-c", "plugin list"});
    CHECK(r.status == cli::kExitOk);
    CHECK(r.out.find("\tactive\t") == std::string::npos);
  }
}

TEST_CASE("plugin list from a -c line prints the discovered set", kCommandLine) {
  ScratchDir dir;
  write_file(dir.path() / "plugins" / "org.example.hello" / "1.0.0" / "plugin.json", hello_manifest(""));
  const auto r = run_cli({"--no-log", "--plugin-path", (dir.path() / "plugins").string(), "-c", "plugin list -json"});
  CHECK(r.status == cli::kExitOk);
  CHECK(r.out.find(R"("id":"org.example.hello")") != std::string::npos);
  CHECK(r.out.find(R"("trust":"unsigned")") != std::string::npos);
}

TEST_CASE("the plugin argv mode lists and refuses what needs the state store", kCommandLine) {
  const auto list = run_cli({"plugin", "list", "--json"});
  CHECK(list.status == cli::kExitOk);
  CHECK(list.out.starts_with("["));
  CHECK(run_cli({"plugin", "frobnicate"}).status == cli::kExitUsage);
  CHECK(run_cli({"plugin", "info", "org.example.none"}).status == cli::kExitFailure);
}

// ---- state store (Q-PLUGIN-19, Q-PLUGIN-22) ----------------------------------

namespace {

/// Points HOME and XDG_DATA_HOME at `dir` for the scope, so the user root
/// and <app data> lie in the scratch directory.
class HomeOverride {
 public:
  explicit HomeOverride(const fs::path& dir) : home_(get("HOME")), xdg_(get("XDG_DATA_HOME")) {
    ::setenv("HOME", dir.c_str(), 1);                              // NOLINT(concurrency-mt-unsafe)
    ::setenv("XDG_DATA_HOME", (dir / "share").c_str(), 1);         // NOLINT(concurrency-mt-unsafe)
  }
  HomeOverride(const HomeOverride&) = delete;
  HomeOverride& operator=(const HomeOverride&) = delete;
  ~HomeOverride() {
    restore("HOME", home_);
    restore("XDG_DATA_HOME", xdg_);
  }

 private:
  static std::optional<std::string> get(const char* name) {
    const char* v = std::getenv(name);  // NOLINT(concurrency-mt-unsafe)
    return v != nullptr ? std::optional<std::string>{v} : std::nullopt;
  }
  static void restore(const char* name, const std::optional<std::string>& value) {
    if (value) {
      ::setenv(name, value->c_str(), 1);  // NOLINT(concurrency-mt-unsafe)
    } else {
      ::unsetenv(name);  // NOLINT(concurrency-mt-unsafe)
    }
  }
  std::optional<std::string> home_;
  std::optional<std::string> xdg_;
};

/// The enabled state stored for `id`; nullopt when none.
std::optional<bool> stored_enabled(const std::string& id) {
  const fs::path file = cli::host_app_data() / "plugins" / "state.json";
  std::ifstream in(file, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const auto state = plugin::perm::parse_state(bytes);
  REQUIRE(state.ok());
  const auto it = state.value().plugins.find(id);
  return it == state.value().plugins.end() ? std::nullopt : std::optional<bool>{it->second.enabled};
}

}  // namespace

TEST_CASE("plugin enable and disable are stored in state.json", kCommandLine) {
  // Regression: the argv mode always failed with PLUGIN-LOAD-014 and an
  // in-session `plugin disable` was never stored.
  ScratchDir dir;
  const HomeOverride home{dir.path()};
  const auto roots = cli::host_roots();
  REQUIRE(roots.size() == 1);  // the user root only: hefesto-cli never scans the system roots
  write_file(roots[0].path / "org.example.hello" / "1.0.0" / "plugin.json", hello_manifest(""));
  CHECK_FALSE(stored_enabled("org.example.hello").has_value());

  CHECK(run_cli({"plugin", "disable", "org.example.hello"}).status == cli::kExitOk);
  CHECK(stored_enabled("org.example.hello") == std::optional<bool>{false});
  CHECK(run_cli({"plugin", "enable", "org.example.hello"}).status == cli::kExitOk);
  CHECK(stored_enabled("org.example.hello") == std::optional<bool>{true});
  const auto unknown = run_cli({"plugin", "disable", "org.example.none"});
  CHECK(unknown.status == cli::kExitFailure);
  CHECK(unknown.err.find("PLUGIN-LOAD-009") != std::string::npos);
  CHECK_FALSE(stored_enabled("org.example.none").has_value());

  // In a session, `plugin disable` is recorded for the next session.
  const auto session = run_cli({"--no-log", "-c", "plugin disable org.example.hello"});
  CHECK(session.status == cli::kExitOk);
  CHECK(stored_enabled("org.example.hello") == std::optional<bool>{false});
}

TEST_CASE("An unreadable state.json is reported and left alone", kGrants) {
  ScratchDir dir;
  const HomeOverride home{dir.path()};
  const fs::path file = cli::host_app_data() / "plugins" / "state.json";
  write_file(file, "not json");
  const auto r = run_cli({"--no-log", "-c", "plugin list"});
  CHECK(r.status == cli::kExitOk);
  CHECK(r.err.find("PLUGIN-SEC-002") != std::string::npos);
  std::ifstream in(file, std::ios::binary);
  const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  CHECK(bytes == "not json");
}

// ---- PLUGIN-SEC-06 ------------------------------------------------------------

namespace {

bool image_loaded_from(const fs::path& dir) {
  const std::string prefix = dir.string();
#if defined(__APPLE__)
  for (std::uint32_t i = 0; i < _dyld_image_count(); ++i) {
    const char* name = _dyld_get_image_name(i);
    if (name != nullptr && std::string_view{name}.starts_with(prefix)) {
      return true;
    }
  }
  return false;
#else
  struct Search {
    std::string prefix;
    bool found = false;
  } search{prefix};
  dl_iterate_phdr(
      [](dl_phdr_info* info, std::size_t, void* data) {
        auto* s = static_cast<Search*>(data);
        if (info->dlpi_name != nullptr && std::string_view{info->dlpi_name}.starts_with(s->prefix)) {
          s->found = true;
        }
        return 0;
      },
      &search);
  return search.found;
#endif
}

void set_search_path(const fs::path& dir) {
  ::setenv("LD_LIBRARY_PATH", dir.c_str(), 1);    // NOLINT(concurrency-mt-unsafe)
  ::setenv("DYLD_LIBRARY_PATH", dir.c_str(), 1);  // NOLINT(concurrency-mt-unsafe)
}

}  // namespace

TEST_CASE("a planted libgeom on the library search path is not loaded (PLUGIN-SEC-06)", kHardening) {
  ScratchDir dir;
  const std::string platform{plugin::build_platform()};
  const fs::path bin = dir.path() / "org.example.sec06" / "1.0.0" / "bin" / platform;
  const fs::path planted = dir.path() / "planted";
  fs::create_directories(bin);
  fs::create_directories(planted);
  const fs::path plugin_lib = bin / fs::path{HEFESTO_SEC06_PLUGIN}.filename();
  fs::copy_file(HEFESTO_SEC06_PLUGIN, plugin_lib);
  fs::copy_file(HEFESTO_SEC06_GEOM, planted / fs::path{HEFESTO_SEC06_GEOM}.filename());
  set_search_path(planted);

  platform::LocalFileSystem files;
  const auto plan = plugin::loader::plan_native_load(files, plugin_lib, platform);
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == plugin::loader::codes::kLoadDependencyRefused);
  CHECK(plan.error().text.find("libgeom") != std::string::npos);
  CHECK_FALSE(image_loaded_from(planted));
}

TEST_CASE("a plugin-local dependency is mapped by absolute path first", kDeps) {
  ScratchDir dir;
  const std::string platform{plugin::build_platform()};
  const fs::path bin = dir.path() / "org.example.sec06" / "1.0.0" / "bin" / platform;
  const fs::path planted = dir.path() / "planted";
  fs::create_directories(bin);
  fs::create_directories(planted);
  const fs::path plugin_lib = bin / fs::path{HEFESTO_SEC06_PLUGIN}.filename();
  const fs::path geom_name = fs::path{HEFESTO_SEC06_GEOM}.filename();
  fs::copy_file(HEFESTO_SEC06_PLUGIN, plugin_lib);
  fs::copy_file(HEFESTO_SEC06_GEOM, bin / geom_name);
  fs::copy_file(HEFESTO_SEC06_GEOM, planted / geom_name);
  set_search_path(planted);

  platform::LocalFileSystem files;
  const auto plan = plugin::loader::plan_native_load(files, plugin_lib, platform);
  REQUIRE(plan.ok());
  REQUIRE(plan.value() == std::vector<fs::path>{bin / geom_name, plugin_lib});
  cli::PosixNativeLoader loader;
  for (const auto& library : plan.value()) {
    REQUIRE(loader.open(library).ok());
  }
  CHECK(image_loaded_from(bin));
  CHECK_FALSE(image_loaded_from(planted));
  CHECK_FALSE(loader.open("relative/lib.so").ok());
}

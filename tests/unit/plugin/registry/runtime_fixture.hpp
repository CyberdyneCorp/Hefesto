// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A Runtime over an in-memory file system with fake plugins behind the
// Instance seam (m13-plugins tasks 6.1-6.3): each fake registers
// `<prefix>::greet` on init and removes it on shutdown, and its init answers
// what the test sets. Owner: LOADER.

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/registry/runtime.hpp"
#include "manifest/manifest_fixture.hpp"

namespace hefesto::plugin::test {

inline const platform::Path kUserRoot = "/home/u/.local/share/hefesto/plugins";
inline const platform::Path kSystemRoot = "/usr/share/hefesto/plugins";
inline const platform::Path kDevRoot = "/work/build/plugins";

struct FakeBehaviour {
  bool init_fails = false;
  int inits = 0;
  int shutdowns = 0;
};

class FakeInstance final : public Instance {
 public:
  FakeInstance(std::string prefix, hefesto::cmd::CommandRegistry* registry, FakeBehaviour& behaviour)
      : prefix_(std::move(prefix)), registry_(registry), behaviour_(behaviour) {}

  hefesto::diag::Status init() override {
    ++behaviour_.inits;
    if (registry_ != nullptr) {
      (void)registry_->add(hefesto::cmd::CommandSpec{prefix_ + "::greet", "", "",
                                            [](hefesto::cmd::CommandContext&, const hefesto::cmd::Invocation&) {
                                              return hefesto::cmd::CommandResult::success("hi");
                                            }},
                           hefesto::cmd::kLayoutClient);
    }
    if (behaviour_.init_fails) {
      return hefesto::diag::make("PLUGIN-LOAD-005", "fake init failure (HF_E_INTERNAL)");
    }
    return hefesto::diag::Done{};
  }

  void shutdown() override {
    ++behaviour_.shutdowns;
    if (registry_ != nullptr) {
      (void)registry_->remove(prefix_ + "::greet", hefesto::cmd::kLayoutClient);
    }
  }

 private:
  std::string prefix_;
  hefesto::cmd::CommandRegistry* registry_;
  FakeBehaviour& behaviour_;
};

class RuntimeFixture {
 public:
  RuntimeFixture() = default;

  /// Writes `<root>/<id>/<version>/plugin.json`.
  void install(const platform::Path& root, nlohmann::ordered_json manifest) {
    const std::string id = manifest["id"];
    const std::string version = manifest["version"];
    (void)files.write_atomic(root / id / version / "plugin.json", manifest.dump());
  }

  /// A minimal manifest depending on `deps` ({id, range} pairs).
  static nlohmann::ordered_json plugin(std::string_view id, std::string_view version, std::string_view prefix,
                                       std::vector<std::pair<std::string, std::string>> deps = {}) {
    auto m = minimal_manifest(id, version, prefix);
    if (!deps.empty()) {
      m["dependencies"] = nlohmann::ordered_json::array();
      for (const auto& [dep, range] : deps) {
        m["dependencies"].push_back({{"id", dep}, {"version", range}});
      }
    }
    return m;
  }

  /// `native`: the default factory over `native` (the C ABI path); null:
  /// the fake instances.
  std::unique_ptr<Runtime> make(Options options = default_options(), NativeLoader* native = nullptr) {
    Services services;
    services.files = &files;
    services.loader = native != nullptr ? native : &no_loader;
    services.commands = &commands;
    services.sink = &sink;
    services.platform = "linux-x86_64";
    services.roots = {{registry::RootKind::user, kUserRoot}, {registry::RootKind::system, kSystemRoot}};
    services.builtins = builtins;
    services.host_version = *manifest::SemVer::parse("1.5.0");
    services.breadcrumbs = breadcrumbs;
    services.tasks = tasks;
    if (native == nullptr && !builtin_abi) {
    services.factory = [this](const LoadRequest& request) -> hefesto::diag::Outcome<std::unique_ptr<Instance>> {
      ++loads;
      return std::unique_ptr<Instance>(std::make_unique<FakeInstance>(request.plugin.manifest.prefix, request.commands,
                                                                      behaviour[request.plugin.manifest.id]));
    };
    }
    return std::make_unique<Runtime>(std::move(services), std::move(options));
  }

  /// Developer mode with every permission the fixtures declare granted.
  static Options default_options() {
    Options o;
    o.developer_mode = true;
    o.yes_permissions = std::vector<std::string>{"layout.read", "layout.write"};
    return o;
  }

  [[nodiscard]] bool has_code(std::string_view code) const {
    for (const auto& d : sink.snapshot()) {
      if (d.code == code) {
        return true;
      }
    }
    return false;
  }

  [[nodiscard]] const hefesto::diag::Diagnostic* find_code(std::string_view code) const {
    seen = sink.snapshot();
    for (const auto& d : seen) {
      if (d.code == code) {
        return &d;
      }
    }
    return nullptr;
  }

  class NoLoader final : public NativeLoader {
   public:
    hefesto::diag::Outcome<LibraryHandle> open(const platform::Path&) override {
      return hefesto::diag::make("PLUGIN-LOAD-102", "fake loader maps nothing");
    }
    hefesto::diag::Outcome<void*> symbol(LibraryHandle, std::string_view) override {
      return hefesto::diag::make("PLUGIN-LOAD-103", "fake loader has no symbols");
    }
    std::string platform() const override { return "linux-x86_64"; }
  };

  platform::MemoryFileSystem files;
  NoLoader no_loader;
  hefesto::cmd::CommandRegistry commands;
  hefesto::diag::CollectingSink sink;
  std::vector<loader::BuiltinEntry> builtins;
  std::map<std::string, FakeBehaviour> behaviour;
  int loads = 0;
  bool builtin_abi = false;  // built-ins through the C ABI path (default factory)
  std::function<BreadcrumbStore*()> breadcrumbs;  // Services::breadcrumbs (empty: in memory)
  platform::TaskExecutor* tasks = nullptr;         // Services::tasks (null: the runtime's own pool)
  mutable std::vector<hefesto::diag::Diagnostic> seen;
};

}  // namespace hefesto::plugin::test

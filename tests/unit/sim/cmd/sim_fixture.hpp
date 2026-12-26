// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A console for the `sim` command tests: a dispatcher with every command
// over an in-memory file system, and a fake engine (the pattern of
// tests/unit/platform/fake_adapter.cpp, in process). The fake's results
// depend only on the deck it loaded:
//   - a deck with an `.op` card gives one point, `out` = 1.2 V;
//   - otherwise a transient plot `time`, `out` of four points whose values
//     follow the deck's hash;
//   - a line holding `fail-timestep` writes the error-stream line
//     `Error: Timestep too small` (the job ends `failed`);
//   - a line holding `hold-run` keeps the run going until cancelled;
//   - a line holding `two-plots` gives two plots as a reused engine names
//     them: `op4` (`out` = 0.5 V) then `tran9` (`time`, `out`, `V(Ab)` of two
//     points) (M9 R13, "Final vector retrieval").
//
// Owner: SIMCMD.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/sim/engine/job_manager.hpp"

namespace hefesto::test::simcmd {

namespace cmd = hefesto::cmd;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;
namespace sim = hefesto::sim;

struct EngineHost {
  std::atomic<int> loads{0};
};

class FakeEngine final : public sim::Engine {
 public:
  explicit FakeEngine(EngineHost& host) : host_(host) {}
  void set_callbacks(sim::EngineCallbacks callbacks) override { callbacks_ = std::move(callbacks); }
  diag::Status load(const std::vector<std::string>& deck, const sim::LoadOptions&) override {
    ++host_.loads;
    deck_ = deck;
    return diag::Done{};
  }
  diag::Status run() override {
    callbacks_.on_state(sim::EngineState::running);
    if (has("fail-timestep")) {
      callbacks_.on_error("Error: Timestep too small");
    }
    report_points();
    if (!has("hold-run")) {
      callbacks_.on_state(sim::EngineState::loaded);
    }
    return diag::Done{};
  }
  diag::Status pause() override { return diag::make("SIM-ENGINE-010", "no analysis is running"); }
  diag::Status resume() override { return diag::make("SIM-ENGINE-011", "engine busy"); }
  diag::Status cancel() override {
    callbacks_.on_state(sim::EngineState::paused);  // the adapter halts a cancelled run as a pause
    return diag::Done{};
  }
  diag::Outcome<std::vector<sim::Vector>> vectors() const override {
    if (has("two-plots")) {
      return std::vector<sim::Vector>{sim::Vector{"out", "voltage", false, {0.5}, {}, "op4"},
                                      sim::Vector{"time", "time", false, {0, 1e-9}, {}, "tran9"},
                                      sim::Vector{"out", "voltage", false, {0.0, 0.9}, {}, "tran9"},
                                      sim::Vector{"V(Ab)", "voltage", false, {0.1, 0.2}, {}, "tran9"}};
    }
    if (has(".op")) {
      return std::vector<sim::Vector>{sim::Vector{"out", "voltage", false, {1.2}, {}}};
    }
    std::uint64_t h = 1469598103934665603ULL;
    for (const std::string& line : deck_) {
      for (const char c : line) {
        h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
      }
    }
    std::vector<double> out(4);
    for (std::size_t i = 0; i < out.size(); ++i) {
      out[i] = static_cast<double>((h >> (8 * i)) & 0xFFU) / 256.0;
    }
    return std::vector<sim::Vector>{sim::Vector{"time", "time", false, {0, 1e-9, 2e-9, 3e-9}, {}},
                                    sim::Vector{"out", "voltage", false, out, {}}};
  }

 private:
  // Q-SIM-40: a transient reports half its points while it runs, half the
  // run done; with `bad-guess` in the deck a tenth (the point count it
  // projects then has another digit count).
  void report_points() const {
    auto held = vectors();
    if (!callbacks_.on_points || has(".op") || has("two-plots") || !held.ok()) {
      return;
    }
    for (sim::Vector& v : held.value()) {
      v.real.resize(2);
    }
    callbacks_.on_points(held.value(), 0, 0.0);
    callbacks_.on_points(held.value(), 2, has("bad-guess") ? 0.1 : 0.5);
  }

  [[nodiscard]] bool has(std::string_view text) const {
    for (const std::string& line : deck_) {
      if (line.find(text) != std::string::npos) {
        return true;
      }
    }
    return false;
  }

  EngineHost& host_;
  sim::EngineCallbacks callbacks_;
  std::vector<std::string> deck_;
};

/// A dispatcher with every command, an editor and a fake engine pool.
struct Console {
  platform::PortableServices services;
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  diag::CollectingSink sink;
  EngineHost host;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit Console(std::uint32_t workers = 2, std::vector<platform::Path> pdk_roots = {})
      : services(platform::PortableOptions{{}, std::move(pdk_roots), true, true}) {
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->add_sink(sink);
    sim::JobManagerOptions o;
    o.make_engine = [this]() -> diag::Outcome<std::unique_ptr<sim::Engine>> {
      return std::unique_ptr<sim::Engine>(std::make_unique<FakeEngine>(host));
    };
    o.pool = sim::PoolInputs{16, 0, 0, workers};
    editor.sim.jobs = sim::JobManager(std::move(o));
    editor.sim.engine = sim::EngineStatus::available;
    file("inv.spice", ".subckt inv A Y VPWR VGND\nR1 A Y 1k\nR2 Y VGND 1k\n.ends\n");
  }

  void file(const std::string& path, std::string_view text) { REQUIRE(services.files().write_atomic(path, text).ok()); }

  [[nodiscard]] std::string read(const std::string& path) {
    auto text = services.files().read(path);
    REQUIRE(text.ok());
    return text.value();
  }

  cmd::CommandResult run(const std::string& name, std::vector<std::string> args,
                         cmd::Origin origin = cmd::Origin::script) {
    cmd::Invocation invocation;
    invocation.name = name;
    invocation.args = std::move(args);
    invocation.origin = origin;
    return dispatcher->execute(invocation);
  }

  cmd::CommandResult sim(std::vector<std::string> args) { return run("sim", std::move(args)); }

  /// `sim <args>` that must succeed; its value as a string.
  std::string ok(std::vector<std::string> args) {
    auto r = sim(args);
    INFO((r.diagnostics.empty() ? std::string{} : r.diagnostics.front().code + " " + r.diagnostics.front().text));
    REQUIRE(r.ok());
    return r.value.to_string();
  }

  /// `sim <args>` that must fail; its first diagnostic's text.
  std::string error(std::vector<std::string> args) {
    auto r = sim(std::move(args));
    REQUIRE_FALSE(r.ok());
    REQUIRE(r.raises);
    REQUIRE_FALSE(r.diagnostics.empty());
    return r.diagnostics.front().text;
  }

  [[nodiscard]] std::string code(std::vector<std::string> args) {
    auto r = sim(std::move(args));
    REQUIRE_FALSE(r.ok());
    return r.diagnostics.front().code;
  }

  /// The inverter testbench of the "Build and run a testbench" scenario,
  /// with a netlist DUT (the layout DUT waits for task 13.4).
  void inverter_testbench(const std::string& name = "inv_tran") {
    ok({"testbench", "new", name});
    ok({"dut", "netlist", "inv.spice", "inv"});
    ok({"pdk", "sky130A"});
    ok({"bind", "A", "in"});
    ok({"bind", "Y", "out"});
    ok({"bind", "VPWR", "vdd"});
    ok({"bind", "VGND", "0"});
    ok({"source", "Vdd", "vdd", "0", "dc", "1.8", "-supply"});
    ok({"source", "Vin", "in", "0", "pulse", "0", "1.8", "1n", "100p", "100p", "5n", "10n"});
    ok({"analysis", "add", "tran", "10p", "20n"});
  }
};

}  // namespace hefesto::test::simcmd

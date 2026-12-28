// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Script plugin limits: the time limit per callback, the memory account of
// Tcl patch 0003 and their settings (capability
// plugin-security-and-platforms, Requirements "Script plugin sandbox",
// "Script plugin memory accounting"; Q-PLUGIN-27, -55, -56, -69; m13-plugins
// tasks 13.3, 13.4). Every behaviour is native: each test runs in both
// magic-compat modes. Owner: SCRIPT.

#include "script/script_fixture.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <span>
#include <utility>
#include <optional>
#include <string>

#include "hefesto/app/settings_stack.hpp"
#include "hefesto/plugin/script/limits.hpp"
#include "hefesto/plugin/script/paint_cap.hpp"
#include "hefesto/plugin/script/policy.hpp"
#include "hefesto/script/interp.hpp"

#include <sys/resource.h>

namespace hefesto::plugin::test {
namespace {

namespace scr = script::codes;
using Clock = std::chrono::steady_clock;

constexpr std::string_view kSpin = R"tcl(
hefesto::plugin::register_command spin {} { while 1 {} }
hefesto::plugin::register_command ping {} { return pong }
)tcl";

constexpr std::string_view kGrow = R"tcl(
hefesto::plugin::register_command grow {} {
    set ::leftover 1
    set s {}
    while 1 { append s [string repeat x 65536] }
}
hefesto::plugin::register_command ping {} { info exists ::leftover }
)tcl";

// The process's peak resident size so far, in bytes (macOS reports bytes, Linux KiB).
std::int64_t peak_rss() {
  rusage usage{};
  (void)getrusage(RUSAGE_SELF, &usage);
#if defined(__APPLE__)
  return static_cast<std::int64_t>(usage.ru_maxrss);
#else
  return static_cast<std::int64_t>(usage.ru_maxrss) * 1024;
#endif
}

// A sized command is refused before it allocates: the peak grows far less
// than the 1.6 GB and more each one would have built.
constexpr std::int64_t kRefusedPeakGrowth = std::int64_t{256} << 20;

std::string first_text(const hefesto::cmd::CommandResult& r) {
  return r.diagnostics.empty() ? std::string{} : r.diagnostics.front().text;
}

void set_user(ScriptFixture& fx, const std::string& key, const std::string& value) {
  fx.session.editor().settings.set(app::SettingLayer::user, key, value);
}

}  // namespace

TEST_CASE("Runaway loop", "[cap:plugin-security-and-platforms][req:Script plugin sandbox][PLUGIN-SEC-04]") {
  ScriptFixture fx{true};
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kSpin}});
  REQUIRE(plugin.limits().time == std::chrono::seconds{10});  // the default
  const auto start = Clock::now();
  const auto r = fx.session.run("hello::spin");
  const auto elapsed = Clock::now() - start;
  REQUIRE_FALSE(r.ok());
  CHECK(first_text(r).find("plugin time limit exceeded") != std::string::npos);
  CHECK(r.diagnostics.front().code == scr::kTimeLimit);
  // The limit runs on Tcl's clock (Tcl_GetTime, the wall clock) and this test measures with steady_clock;
  // a host that slews its wall clock (time sync on the project's Mac runner) saw the limit stop at
  // 9.999998917 s of steady time, so the lower bound allows clock skew, as the 1 s case below does.
  CHECK(elapsed >= std::chrono::milliseconds{9900});
  CHECK(elapsed < std::chrono::seconds{30});
  // The host stays responsive, and so does the plugin.
  CHECK(fx.session.run("hello::ping").value.to_string() == "pong");
  CHECK(fx.session.run("box 0 0 1 1").ok());
}

TEST_CASE("A per-plugin time limit applies to every callback",
          "[cap:plugin-security-and-platforms][req:Script plugin sandbox]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  set_user(fx, "plugins.script.timeLimitSeconds.org.example.hello", "1");
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kSpin}});
  REQUIRE(plugin.limits().time == std::chrono::seconds{1});
  const auto start = Clock::now();
  const auto r = fx.session.run("hello::spin");
  const auto elapsed = Clock::now() - start;
  REQUIRE_FALSE(r.ok());
  CHECK(first_text(r).find("plugin time limit exceeded") != std::string::npos);
  // Tcl's limit reads the wall clock (Tcl_GetTime), this test the steady one:
  // under load the limit was seen firing a few microseconds before 1 s here.
  CHECK(elapsed >= std::chrono::milliseconds{900});
  CHECK(elapsed < std::chrono::seconds{10});
  CHECK(fx.session.run("hello::ping").value.to_string() == "pong");
  // `catch` in the plugin cannot absorb the limit.
  ScriptFixture other{compat};
  set_user(other, "plugins.script.timeLimitSeconds.org.example.hello", "1");
  (void)other.load({.script = "hefesto::plugin::register_command spin {} { catch { while 1 {} }; return caught }"});
  CHECK(first_text(other.session.run("hello::spin")).find("plugin time limit exceeded") != std::string::npos);
}

TEST_CASE("A time limit in init fails the load", "[cap:plugin-security-and-platforms][req:Script plugin sandbox]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  set_user(fx, "plugins.script.timeLimitSeconds.org.example.hello", "1");
  script::ScriptPlugin& plugin = fx.make({.script = "while 1 {}"});
  const auto status = plugin.init();
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "PLUGIN-LOAD-005");
  CHECK(fx.saw(scr::kTimeLimit, "plugin time limit exceeded"));
  CHECK(plugin.slot().state == abi::SlotState::failed);
}

TEST_CASE("Time limit setting: 1-600 s, clamped at and one past each bound",
          "[cap:plugin-security-and-platforms][req:Script plugin sandbox][Q-PLUGIN-55]") {
  // limit_value is a pure function of the setting text: no magic-compat input.
  struct Row {
    std::optional<std::string> text;
    std::int64_t used;
    bool warned;
  };
  for (const Row& row : {Row{std::nullopt, 10, false}, Row{"1", 1, false}, Row{"0", 1, true}, Row{"600", 600, false},
                         Row{"601", 600, true}, Row{"-5", 1, true}, Row{"99999999999999999999", 600, true},
                         Row{"abc", 10, true}, Row{"", 10, true}, Row{"10s", 10, true}, Row{"+5", 10, true}}) {
    INFO(row.text.value_or("(none)"));
    const auto v = script::limit_value(script::kTimeLimitRule, "org.example.hello", row.text);
    CHECK(v.value == row.used);
    CHECK(v.warning.has_value() == row.warned);
    if (v.warning) {
      CHECK(v.warning->code == scr::kSettingValue);
      CHECK(v.warning->severity == hefesto::diag::Severity::warning);
      CHECK(v.warning->text.find("plugins.script.timeLimitSeconds.org.example.hello") == 0);
    }
  }
}

TEST_CASE("Memory limit setting: 16-16384 MiB, clamped at and one past each bound",
          "[cap:plugin-security-and-platforms][req:Script plugin memory accounting][Q-PLUGIN-56]") {
  // limit_value is a pure function of the setting text: no magic-compat input.
  struct Row {
    std::optional<std::string> text;
    std::int64_t used;
    bool warned;
  };
  for (const Row& row : {Row{std::nullopt, 512, false}, Row{"16", 16, false}, Row{"15", 16, true},
                         Row{"16384", 16384, false}, Row{"16385", 16384, true}, Row{"64", 64, false},
                         Row{"1.5", 512, true}}) {
    INFO(row.text.value_or("(none)"));
    const auto v = script::limit_value(script::kMemoryLimitRule, "org.example.hello", row.text);
    CHECK(v.value == row.used);
    CHECK(v.warning.has_value() == row.warned);
  }
}

TEST_CASE("Out-of-range limit settings are clamped with a warning at load",
          "[cap:plugin-security-and-platforms][req:Script plugin sandbox][Q-PLUGIN-55]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  set_user(fx, "plugins.script.timeLimitSeconds.org.example.hello", "601");
  set_user(fx, "plugins.script.memoryLimitMiB.org.example.hello", "8");
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kSpin}});
  CHECK(plugin.limits().time == std::chrono::seconds{600});
  CHECK(plugin.limits().memory_bytes == std::uint64_t{16} << 20U);
  CHECK(fx.saw(scr::kSettingValue, "timeLimitSeconds.org.example.hello"));
  CHECK(fx.saw(scr::kSettingValue, "memoryLimitMiB.org.example.hello"));
  // Another plugin's setting does not apply.
  script::ScriptPlugin& other = fx.load({.id = "org.example.other", .prefix = "other", .script = std::string{kSpin}});
  CHECK(other.limits().time == std::chrono::seconds{10});
}

TEST_CASE("Runaway allocation",
          "[cap:plugin-security-and-platforms][req:Script plugin memory accounting][PLUGIN-SEC-10]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  set_user(fx, "plugins.script.memoryLimitMiB.org.example.hello", "64");
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kGrow}});
  REQUIRE(plugin.limits().memory_bytes == std::uint64_t{64} << 20U);
  REQUIRE(plugin.generation() == 1);
  const auto start = Clock::now();
  const auto r = fx.session.run("hello::grow");
  REQUIRE_FALSE(r.ok());
  CHECK(r.diagnostics.front().code == scr::kMemoryLimit);
  CHECK(first_text(r).find("plugin memory limit exceeded") != std::string::npos);
  CHECK(Clock::now() - start < std::chrono::seconds{10});  // stopped by the account, not the time limit
  // The host stays responsive, and the next call runs in a fresh interpreter.
  CHECK(fx.session.run("box 0 0 1 1").ok());
  CHECK(plugin.generation() == 2);
  CHECK(fx.session.run("hello::ping").value.to_string() == "0");
  CHECK(plugin.memory_balance() < (std::int64_t{1} << 20));
}

// Regression (fuzz_plugin_script_api, CI run 52203832721): the account
// stopped an evaluation only at the command boundary after the excess, so
// one `lrepeat 200000000 x` allocated 1.6 GB under a 16 MiB limit and the
// fuzzer ran out of memory. A command that sizes its result from a number
// now fails before allocating when the result would pass the limit.
constexpr std::string_view kSized = R"tcl(
hefesto::plugin::register_command lrep {} { lrepeat 200000000 x }
hefesto::plugin::register_command srep {} { string repeat x 2000000000 }
hefesto::plugin::register_command fmt {} { format %2000000000s x }
hefesto::plugin::register_command fmtstar {} { format %*s 2000000000 x }
hefesto::plugin::register_command bin {} { binary format x2000000000 }
hefesto::plugin::register_command child {} {
    interp create -safe c
    c eval { interp create -safe g; g eval { lrepeat 200000000 x } }
}
hefesto::plugin::register_command caught {} { catch { lrepeat 200000000 x }; return survived }
hefesto::plugin::register_command small {} {
    list [llength [lrepeat 1000 x]] [string length [string repeat ab 1000]] \
        [string length [format %100s x]] [string length [binary format a10x5 y]]
}
)tcl";

TEST_CASE("A command sized past the memory limit fails before it allocates",
          "[cap:plugin-security-and-platforms][req:Script plugin memory accounting][Q-PLUGIN-69]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  set_user(fx, "plugins.script.memoryLimitMiB.org.example.hello", "16");
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kSized}});
  REQUIRE(plugin.generation() == 1);
  CHECK(fx.session.run("hello::small").value.to_string() == "1000 2000 100 15");
  std::uint32_t resets = 1;
  const std::int64_t peak = peak_rss();
  for (const char* command : {"lrep", "srep", "fmt", "fmtstar", "bin", "child", "caught"}) {
    INFO(command);
    const auto start = Clock::now();
    const auto r = fx.session.run(std::string{"hello::"} + command);
    REQUIRE_FALSE(r.ok());
    CHECK(r.diagnostics.front().code == scr::kMemoryLimit);
    CHECK(Clock::now() - start < std::chrono::seconds{5});  // refused, not built
    CHECK(plugin.generation() == ++resets);                  // reset as for any excess
    CHECK(plugin.memory_balance() < (std::int64_t{4} << 20));
  }
  CHECK(peak_rss() - peak < kRefusedPeakGrowth);
  // The host and the plugin stay usable.
  CHECK(fx.session.run("box 0 0 1 1").ok());
  CHECK(fx.session.run("hello::small").value.to_string() == "1000 2000 100 15");
}

TEST_CASE("An init sized past the memory limit fails the load",
          "[cap:plugin-security-and-platforms][req:Script plugin memory accounting][Q-PLUGIN-69]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  set_user(fx, "plugins.script.memoryLimitMiB.org.example.hello", "16");
  // The input of the fuzz crash: a sized command in a word of init.
  script::ScriptPlugin& plugin = fx.make({.script = "festo::plugin::regin [lrepeat 200000000 x]}\n"});
  const std::int64_t peak = peak_rss();
  const auto status = plugin.init();
  CHECK(peak_rss() - peak < kRefusedPeakGrowth);
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "PLUGIN-LOAD-005");
  CHECK(fx.saw(scr::kMemoryLimit, "plugin memory limit exceeded"));
  CHECK(plugin.slot().state == abi::SlotState::failed);
}

TEST_CASE("The memory account charges and credits a plugin's own allocations",
          "[cap:plugin-security-and-platforms][req:Script plugin memory accounting][Q-PLUGIN-27]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  script::ScriptPlugin& plugin = fx.load({.script = R"tcl(
hefesto::plugin::register_command hold {} { set ::big [string repeat x 4000000]; return }
hefesto::plugin::register_command drop {} { unset ::big; return }
)tcl"});
  const std::int64_t before = plugin.memory_balance();
  REQUIRE(fx.session.run("hello::hold").ok());
  const std::int64_t held = plugin.memory_balance();
  CHECK(held - before >= 4000000);
  REQUIRE(fx.session.run("hello::drop").ok());
  CHECK(held - plugin.memory_balance() >= 3900000);
  // Another interpreter's allocations are not charged to the plugin.
  REQUIRE(fx.session.script("set ::elsewhere [string repeat y 4000000]; string length $::elsewhere") ==
          std::optional<std::string>{"4000000"});
  CHECK(plugin.memory_balance() - before < 4000000);
}

TEST_CASE("A memory reset re-runs init and keeps the plugin's commands",
          "[cap:plugin-security-and-platforms][req:Script plugin memory accounting][Q-PLUGIN-59]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  set_user(fx, "plugins.script.memoryLimitMiB.org.example.hello", "16");
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kGrow} + R"tcl(
incr ::inits
hefesto::plugin::register_command inits {} { return $::inits }
)tcl"});
  REQUIRE_FALSE(fx.session.run("hello::grow").ok());
  REQUIRE_FALSE(fx.session.run("hello::grow").ok());
  CHECK(plugin.generation() == 3);
  CHECK(fx.session.run("hello::inits").value.to_string() == "1");
  CHECK(fx.session.run("hello::ping").ok());
  CHECK(plugin.slot().registrations[abi::ExtensionKind::command] == 3);  // re-bound, not registered again
}

TEST_CASE("A nested callback past the memory limit resets once the outer one ends",
          "[cap:plugin-security-and-platforms][req:Script plugin memory accounting]") {
  const bool compat = GENERATE(true, false);
  ScriptFixture fx{compat};
  set_user(fx, "plugins.script.memoryLimitMiB.org.example.hello", "16");
  script::ScriptPlugin& plugin = fx.load({.script = std::string{kGrow} + R"tcl(
hefesto::plugin::register_command outer {} {
    catch {hefesto::plugin::run_command "hello::grow"}
    return survived
}
)tcl"});
  const auto r = fx.session.run("hello::outer");
  CHECK_FALSE(r.ok());  // the cancellation unwinds the outer callback too
  CHECK(plugin.generation() == 2);
  CHECK(fx.session.run("hello::ping").value.to_string() == "0");
}

TEST_CASE("The policy of a script plugin follows its grants",
          "[cap:plugin-security-and-platforms][req:Script plugin sandbox]") {
  const auto grants = [](std::vector<std::string> texts) {
    return perm::PermissionSet::parse(texts).value();
  };
  script::PolicyInputs in{"org.example.hello", "/plugins/org.example.hello/1.0.0", "/appdata", "/work",
                          {"/home/u/picked.txt"}, std::chrono::seconds{7}};
  const auto none = script::make_policy(grants({}), in);
  CHECK(none.granted_roots.empty());
  CHECK(none.read_only_roots == std::vector<platform::Path>{"/plugins/org.example.hello/1.0.0"});
  CHECK(none.limits.time_limit == std::chrono::milliseconds{7000});
  CHECK_FALSE(none.stdin_readable);
  CHECK(none.environment.empty());
  const auto all = script::make_policy(
      grants({"files.write:plugin-data", "files.read:user-picked", "project.write"}), in);
  CHECK(all.granted_roots == std::vector<platform::Path>{"/appdata/plugin-data/org.example.hello",
                                                         "/work/plugins/org.example.hello"});
  CHECK(all.read_only_roots == std::vector<platform::Path>{"/plugins/org.example.hello/1.0.0", "/home/u/picked.txt",
                                                           "/work"});
}

TEST_CASE("snapshot_paint cap: 1000000 rectangles at the cap, 1000001 refused",
          "[cap:plugin-api][req:Plugin input limits][req:Script plugins][Q-PLUGIN-58]") {
  // drain_paint is a pure function of what the iterator yields: no magic-compat input.
  const auto run = [](std::size_t total) {
    std::size_t yielded = 0;
    std::size_t taken = 0;
    const auto drained = script::drain_paint(
        [&](std::span<hf_rect> batch, std::uint32_t& count) {
          const std::size_t n = std::min(batch.size(), total - yielded);
          yielded += n;
          count = static_cast<std::uint32_t>(n);
          return HF_OK;
        },
        script::kMaxPaintRects, [&taken](const hf_rect&) { ++taken; });
    return std::pair{drained.end, taken};
  };
  const auto at = run(script::kMaxPaintRects);
  CHECK(at.first == script::PaintEnd::done);
  CHECK(at.second == script::kMaxPaintRects);
  const auto past = run(script::kMaxPaintRects + 1);
  CHECK(past.first == script::PaintEnd::too_many);
  CHECK(past.second < script::kMaxPaintRects + 1);
  const auto failed = script::drain_paint([](std::span<hf_rect>, std::uint32_t&) { return HF_E_STATE; },
                                          script::kMaxPaintRects, [](const hf_rect&) {});
  CHECK(failed.end == script::PaintEnd::failed);
  CHECK(failed.status == HF_E_STATE);
}

// Regression (review of PR #198): with the 16 MiB minimum memory limit a
// plugin could still make the host build a 1000000-rectangle list (hundreds
// of MiB its Tcl account never sees).
TEST_CASE("snapshot_paint cap follows the plugin's memory limit",
          "[cap:plugin-api][req:Plugin input limits][req:Script plugin memory accounting][Q-PLUGIN-58]") {
  CHECK(script::paint_rect_cap(std::uint64_t{16} << 20U) == (std::uint64_t{16} << 20U) / script::kPaintRectBytes);
  CHECK(script::paint_rect_cap(std::uint64_t{16} << 20U) < script::kMaxPaintRects);
  CHECK(script::paint_rect_cap(std::uint64_t{512} << 20U) == script::kMaxPaintRects);  // the default limit
  CHECK(script::paint_rect_cap(std::uint64_t{16384} << 20U) == script::kMaxPaintRects);
}

// Native, one behaviour in both magic-compat modes (Q-PLUGIN-58); run once:
// it paints 32768 separate squares one command at a time. Each paint once
// recomputed the cell's bounding box over every tile, O(n^2) in all (80 s
// in a debug build, past the 600 s ctest timeout under ThreadSanitizer);
// the regression test of that is "the bounding box does not visit every
// tile" (tests/unit/db/plane_test.cpp).
TEST_CASE("snapshot_paint past the memory-limit cap fails with PLUGIN-SCR-005",
          "[cap:plugin-api][req:Plugin input limits][req:Script plugin memory accounting][Q-PLUGIN-58]") {
  ScriptFixture fx;
  set_user(fx, "plugins.script.memoryLimitMiB.org.example.hello", "16");
  set_user(fx, "plugins.script.timeLimitSeconds.org.example.hello", "600");
  fx.session.edit_new("top");
  const std::size_t cap = script::paint_rect_cap(std::uint64_t{16} << 20U);
  (void)fx.load({.script = R"tcl(
# n unit squares of m1 in one row, one apart: no two merge into one tile.
hefesto::plugin::register_command fill {{n int required}} {
    for {set i 0} {$i < $n} {incr i} {
        set x [expr {2 * $i}]
        hefesto::plugin::run_command "box values $x 0 [expr {$x + 1}] 1"
        hefesto::plugin::run_command "paint m1"
    }
} -mutates 1
hefesto::plugin::register_command rects {} {
    set s [hefesto::plugin::snapshot_open]
    set c [hefesto::plugin::snapshot_cell_find $s top]
    set r [catch {llength [hefesto::plugin::snapshot_paint $s $c m1]} message]
    hefesto::plugin::release $s
    return [list $r $message]
}
)tcl"});
  REQUIRE(fx.session.run("hello::fill -n " + std::to_string(cap)).ok());
  CHECK(fx.session.run("hello::rects").value.to_string() == "0 " + std::to_string(cap));  // at the cap
  fx.session.ok("box values -2 0 -1 1; paint m1");
  const std::string past = fx.session.run("hello::rects").value.to_string();  // one past it
  CHECK(past.find("1 {snapshot_paint: more than " + std::to_string(cap) + " rectangles") == 0);
}

}  // namespace hefesto::plugin::test

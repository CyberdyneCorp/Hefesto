// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Plugin commands through the C ABI: register_command, the handler call,
// run_command, results and the registration caps (capability plugin-api,
// requirements "Plugin commands in the command API", "Plugin command
// arguments and results", "Command thread identity", "Plugin input
// limits"). Owner: CMD (m13-plugins tasks 8.1-8.4).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>
#include <thread>
#include <vector>

#include "bridge/abi_fixture.hpp"
#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/bridge/codes.hpp"
#include "hefesto/plugin/bridge/registration.hpp"
#include "hefesto/plugin/bridge/result.hpp"
#include "hefesto/plugin/bridge/values.hpp"

namespace {

using hefesto::plugin::test::AbiSession;
using hefesto::plugin::test::arg;
using hefesto::plugin::test::command;
using hefesto::plugin::test::has_code;
using hefesto::plugin::test::str;
namespace bridge = hefesto::plugin::bridge;
namespace abi_codes = hefesto::plugin::codes;

/// The `viafix::stitch` fixture: paints `-count` squares on `-layer` through
/// run_command, then answers `status`; counts its calls.
struct Stitch {
  const hf_host_api* host = nullptr;
  int calls = 0;
  int fail_after = -1;  // the paint after which HF_E_INTERNAL is returned
  double pitch = 0.0;
};

hf_status stitch(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) {
  auto& self = *static_cast<Stitch*>(user);
  ++self.calls;
  self.pitch = call->args[0].d;
  const std::string layer{call->args[1].s.data, call->args[1].s.len};
  for (std::int64_t i = 0; i < call->args[2].i; ++i) {
    if (i == self.fail_after) {
      return HF_E_INTERNAL;
    }
    const std::string box = "box values " + std::to_string(i * 20) + "i 0i " + std::to_string(i * 20 + 10) + "i 10i";
    if (self.host->run_command(ctx, str(box), nullptr, nullptr) != HF_OK ||
        self.host->run_command(ctx, str("paint " + layer), nullptr, nullptr) != HF_OK) {
      return HF_E_INTERNAL;
    }
  }
  result->kind = HF_VALUE_DOUBLE;
  result->d = 2.0;
  return self.fail_after >= 0 ? HF_E_INTERNAL : HF_OK;
}

std::vector<hf_arg_desc> stitch_args() {
  std::vector<hf_arg_desc> args{arg("pitch", HF_ARG_DOUBLE, false), arg("layer", HF_ARG_LAYER),
                                arg("count", HF_ARG_INT, false)};
  args[0].default_value.kind = HF_VALUE_DOUBLE;
  args[0].default_value.d = 0.34;
  args[2].default_value.kind = HF_VALUE_INT;
  args[2].default_value.i = 40;
  return args;
}

hf_status nothing(hf_ctx, void*, const hf_command_call*, hf_value*) {
  return HF_OK;
}

}  // namespace

TEST_CASE("A native command through the ABI is one undo step", "[cap:plugin-api][req:Plugin commands in the command API]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  s.session.edit_new("inv");
  Stitch fixture{&s.host()};
  const auto args = stitch_args();
  const hf_command_desc desc = command("stitch", &stitch, &fixture, &args, true);
  REQUIRE(s.in_init([&] { return s.host().register_command(s.ctx(), &desc); }) == HF_OK);
  const std::string before = s.session.paint("inv");
  const auto r = s.session.run("viafix::stitch -layer metal1");
  REQUIRE(r.ok());
  CHECK(r.value.to_string() == "2.0");
  CHECK(fixture.pitch == 0.34);
  CHECK(s.session.log().history().back() == "viafix::stitch -pitch 0.34 -layer metal1 -count 40");
  s.session.ok("undo");
  CHECK(s.session.paint("inv") == before);  // the 40 paints are one step
  // Argument type checked by the host: the handler is not called.
  CHECK(has_code(s.session.run("viafix::stitch -pitch abc -layer metal1"), bridge::codes::kBadArgument));
  CHECK(fixture.calls == 1);
}

TEST_CASE("A failing native command rolls back", "[cap:plugin-api][req:Plugin commands in the command API]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  s.session.edit_new("inv");
  Stitch fixture{&s.host(), 0, 3};
  const auto args = stitch_args();
  const hf_command_desc desc = command("stitch", &stitch, &fixture, &args, true);
  REQUIRE(s.in_init([&] { return s.host().register_command(s.ctx(), &desc); }) == HF_OK);
  const std::string before = s.session.paint("inv");
  const std::size_t steps = s.session.editor().undo.step_count();
  const auto r = s.session.run("viafix::stitch -layer metal1");
  CHECK_FALSE(r.ok());
  CHECK(has_code(r, bridge::codes::kCommandFailed));
  CHECK(s.session.paint("inv") == before);
  CHECK(s.session.editor().undo.step_count() == steps);
}

TEST_CASE("run_command from a plugin thread", "[cap:plugin-api][req:Command thread identity]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  s.session.edit_new("inv");
  hf_status status = HF_OK;
  std::thread worker{[&] { status = s.host().run_command(s.ctx(), str("paint metal1"), nullptr, nullptr); }};
  worker.join();
  CHECK(status == HF_E_WRONG_THREAD);
  CHECK(s.slot.codes().empty());  // no side effect
  // On the command thread: the result text is borrowed until released.
  hf_str text{};
  hf_buffer owner = nullptr;
  REQUIRE(s.host().run_command(s.ctx(), str("box values 0i 0i 10i 20i"), &text, &owner) == HF_OK);
  REQUIRE(s.host().run_command(s.ctx(), str("box width"), &text, &owner) == HF_OK);
  CHECK(std::string(text.data, text.len) == "10");
  CHECK(s.host().release(s.ctx(), owner) == HF_OK);
  CHECK(s.host().run_command(s.ctx(), str("nosuchcommand"), nullptr, nullptr) == HF_E_NOT_FOUND);
  CHECK(s.host().run_command(s.ctx(), str("box; box"), nullptr, nullptr) == HF_E_INVALID_ARG);
  CHECK(s.host().run_command(s.ctx(), str("box"), &text, nullptr) == HF_E_INVALID_ARG);
}

TEST_CASE("Registration states and names", "[cap:plugin-api][req:Plugin commands in the command API]") {
  AbiSession s;
  const hf_command_desc desc = command("greet", &nothing);
  CHECK(s.host().register_command(s.ctx(), &desc) == HF_E_STATE);  // outside init
  CHECK(s.slot.count(abi_codes::kRegOutsideInit) == 1);
  for (const char* bad : {"Greet", "1greet", "gr-eet", ""}) {
    const hf_command_desc named = command(bad, &nothing);
    CHECK(s.in_init([&] { return s.host().register_command(s.ctx(), &named); }) == HF_E_INVALID_ARG);
  }
  CHECK(s.slot.count(abi_codes::kRegBadName) == 4);
  const hf_command_desc no_handler = command("greet", nullptr);
  CHECK(s.in_init([&] { return s.host().register_command(s.ctx(), &no_handler); }) == HF_E_INVALID_ARG);
  hf_command_desc short_desc = command("greet", &nothing);
  short_desc.struct_size = offsetof(hf_command_desc, handler);  // an older plugin without the handler field
  CHECK(s.in_init([&] { return s.host().register_command(s.ctx(), &short_desc); }) == HF_E_INVALID_ARG);
  s.slot->declared = {};
  CHECK(s.in_init([&] { return s.host().register_command(s.ctx(), &desc); }) == HF_E_UNDECLARED);
  CHECK(s.slot.count(abi_codes::kRegUndeclared) == 1);
}

TEST_CASE("Too many commands", "[cap:plugin-api][req:Plugin input limits]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  std::vector<std::string> names;
  for (std::uint32_t i = 0; i <= bridge::kMaxCommandsPerPlugin; ++i) {
    names.push_back("c" + std::to_string(i));
  }
  hf_status last = HF_OK;
  const hf_status first_1024 = s.in_init([&] {
    hf_status status = HF_OK;
    for (std::uint32_t i = 0; i < bridge::kMaxCommandsPerPlugin && status == HF_OK; ++i) {
      const hf_command_desc d = command(names[i], &nothing);
      status = s.host().register_command(s.ctx(), &d);
    }
    const hf_command_desc d = command(names.back(), &nothing);
    last = s.host().register_command(s.ctx(), &d);
    return status;
  });
  CHECK(first_1024 == HF_OK);
  CHECK(last == HF_E_LIMIT);
  CHECK(s.slot.count(abi_codes::kRegLimit) == 1);
  CHECK(s.session.commands().find("viafix::c1023", hefesto::cmd::kScriptClient) != nullptr);
  CHECK(s.session.commands().find("viafix::c1024", hefesto::cmd::kScriptClient) == nullptr);
}

TEST_CASE("Schema caps", "[cap:plugin-api][req:Plugin input limits]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  std::vector<std::string> names;
  for (int i = 0; i <= 32; ++i) {
    names.push_back("a" + std::to_string(i));
  }
  std::vector<hf_arg_desc> args;
  for (std::uint32_t i = 0; i < bridge::kMaxSchemaArgs; ++i) {
    args.push_back(arg(names[i], HF_ARG_INT, false));
  }
  const auto try_register = [&](std::string_view name, const std::vector<hf_arg_desc>& a) {
    const hf_command_desc d = command(name, &nothing, nullptr, &a);
    return s.in_init([&] { return s.host().register_command(s.ctx(), &d); });
  };
  CHECK(try_register("thirtytwo", args) == HF_OK);
  args.push_back(arg(names[32], HF_ARG_INT, false));
  CHECK(try_register("thirtythree", args) == HF_E_LIMIT);

  std::vector<std::string> values;
  for (std::uint32_t i = 0; i <= bridge::kMaxEnumValues; ++i) {
    values.push_back("v" + std::to_string(i));
  }
  std::vector<hf_str> enums;
  for (std::uint32_t i = 0; i < bridge::kMaxEnumValues; ++i) {
    enums.push_back(str(values[i]));
  }
  std::vector<hf_arg_desc> one{arg("mode", HF_ARG_ENUM)};
  one[0].enum_values = enums.data();
  one[0].enum_count = static_cast<std::uint32_t>(enums.size());
  CHECK(try_register("e256", one) == HF_OK);
  enums.push_back(str(values.back()));
  one[0].enum_values = enums.data();
  one[0].enum_count = static_cast<std::uint32_t>(enums.size());
  CHECK(try_register("e257", one) == HF_E_LIMIT);

  const std::string at(bridge::kMaxEnumValueBytes, 'x');
  const std::string past(bridge::kMaxEnumValueBytes + 1, 'x');
  hf_str long_values[2] = {str(at), str(past)};  // NOLINT(cppcoreguidelines-avoid-c-arrays)
  one[0].enum_values = long_values;
  one[0].enum_count = 1;
  CHECK(try_register("e64", one) == HF_OK);
  one[0].enum_values = long_values + 1;
  CHECK(try_register("e65", one) == HF_E_LIMIT);
}

TEST_CASE("Descriptor string caps", "[cap:plugin-api][req:Plugin input limits]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  const std::string help_at(64 * 1024, 'h');
  const std::string help_past(64 * 1024 + 1, 'h');
  hf_command_desc d = command("helped", &nothing);
  d.help = str(help_at);
  CHECK(s.in_init([&] { return s.host().register_command(s.ctx(), &d); }) == HF_OK);
  d = command("overhelped", &nothing);
  d.help = str(help_past);
  CHECK(s.in_init([&] { return s.host().register_command(s.ctx(), &d); }) == HF_E_LIMIT);
  const std::string default_at(4096, 'd');
  const std::string default_past(4097, 'd');
  std::vector<hf_arg_desc> args{arg("s", HF_ARG_STRING, false)};
  args[0].default_value.kind = HF_VALUE_STRING;
  args[0].default_value.s = str(default_at);
  d = command("defaulted", &nothing, nullptr, &args);
  CHECK(s.in_init([&] { return s.host().register_command(s.ctx(), &d); }) == HF_OK);
  args[0].default_value.s = str(default_past);
  d = command("overdefaulted", &nothing, nullptr, &args);
  CHECK(s.in_init([&] { return s.host().register_command(s.ctx(), &d); }) == HF_E_LIMIT);
}

TEST_CASE("Result list and text caps", "[cap:plugin-api][req:Plugin input limits]") {
  // This layer reads no magic-compat setting, so one run covers both modes; the session-level
  // tests run the same caps in each mode.
  std::vector<hf_value> items(bridge::kMaxResultElements, bridge::make_value(HF_VALUE_NONE));
  hf_value list = bridge::make_value(HF_VALUE_LIST);
  list.items = items.data();
  list.count = items.size();
  CHECK(bridge::from_plugin_value(&list, "x").ok());
  items.push_back(bridge::make_value(HF_VALUE_NONE));
  list.items = items.data();
  list.count = items.size();
  const auto past = bridge::from_plugin_value(&list, "x");
  REQUIRE_FALSE(past.ok());
  CHECK(past.error().code == bridge::codes::kResultTooLarge);

  const std::string at(bridge::kMaxResultBytes, 'r');
  hf_value text = bridge::make_value(HF_VALUE_STRING);
  text.s = str(at);
  CHECK(bridge::from_plugin_value(&text, "x").ok());
  const std::string over(bridge::kMaxResultBytes + 1, 'r');
  text.s = str(over);
  CHECK(bridge::from_plugin_value(&text, "x").error().code == bridge::codes::kResultTooLarge);
  // Malformed results.
  hf_value bad = bridge::make_value(99);
  CHECK_FALSE(bridge::from_plugin_value(&bad, "x").ok());
  text.s = hf_str{"a\0b", 3};
  CHECK_FALSE(bridge::from_plugin_value(&text, "x").ok());
}

TEST_CASE("run_command applies the command classes", "[cap:plugin-security-and-platforms][req:Built-in command classes for plugins]") {
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  s.session.edit_new("inv");
  CHECK(s.host().run_command(s.ctx(), str("quit"), nullptr, nullptr) == HF_E_PERMISSION);
  CHECK(s.slot.count("PLUGIN-SEC-001") == 1);
  s.slot->granted = hefesto::plugin::perm::PermissionSet{};  // no layout.write
  const std::string before = s.session.paint("inv");
  CHECK(s.host().run_command(s.ctx(), str("paint metal1"), nullptr, nullptr) == HF_E_PERMISSION);
  CHECK(s.session.paint("inv") == before);
}

namespace {

/// A result of `levels` lists nested inside each other, the innermost
/// holding one NONE.
struct Deep {
  std::vector<hf_value> nodes;
  explicit Deep(std::size_t levels) : nodes(levels + 1, bridge::make_value(HF_VALUE_LIST)) {
    for (std::size_t i = 0; i < levels; ++i) {
      nodes[i].items = &nodes[i + 1];
      nodes[i].count = 1;
    }
    nodes[levels] = bridge::make_value(HF_VALUE_NONE);
  }
};

hf_status deep_result(hf_ctx, void* user, const hf_command_call*, hf_value* result) {
  *result = static_cast<Deep*>(user)->nodes.front();
  return HF_OK;
}

hf_status emit_one(hf_ctx ctx, void* user, const hf_command_call*, hf_value*) {
  const auto* host = static_cast<const hf_host_api*>(user);
  hf_diagnostic d{};
  d.struct_size = sizeof d;
  d.severity = HF_SEVERITY_WARNING;
  d.code = str("DRC-RULE-001");  // imitates a host code
  d.text = str("pitch below minimum");
  return host->emit_diagnostic(ctx, &d) == HF_OK ? HF_OK : HF_E_INTERNAL;
}

}  // namespace

TEST_CASE("List results nest at most 32 deep", "[cap:plugin-api][req:Plugin input limits]") {
  // Q-PLUGIN-36: 32 nested lists pass, the 33rd fails with PLUGIN-CMD-004.
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  Deep at{bridge::kMaxResultDepth};
  Deep past{bridge::kMaxResultDepth + 1};
  const hf_command_desc at_desc = command("at", &deep_result, &at);
  const hf_command_desc past_desc = command("past", &deep_result, &past);
  REQUIRE(s.in_init([&] { return s.host().register_command(s.ctx(), &at_desc); }) == HF_OK);
  REQUIRE(s.in_init([&] { return s.host().register_command(s.ctx(), &past_desc); }) == HF_OK);
  const auto ok = s.session.run("viafix::at");
  CHECK(ok.ok());
  const auto refused = s.session.run("viafix::past");
  CHECK_FALSE(refused.ok());
  CHECK(has_code(refused, bridge::codes::kResultTooLarge));
}

TEST_CASE("A run_command line is capped at 1 MiB with PLUGIN-CMD-002", "[cap:plugin-api][req:Plugin input limits]") {
  // Regression: the over-long line was refused with the registration code
  // PLUGIN-REG-004.
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  s.session.edit_new("inv");
  std::string at = "box";
  at.resize(hefesto::plugin::abi::kMaxStringArgument, ' ');
  CHECK(s.host().run_command(s.ctx(), str(at), nullptr, nullptr) != HF_E_LIMIT);  // the command itself ran
  CHECK(s.slot.count(bridge::codes::kBadArgument) == 0);
  const std::string past = at + " ";
  CHECK(s.host().run_command(s.ctx(), str(past), nullptr, nullptr) == HF_E_LIMIT);
  CHECK(s.slot.count(bridge::codes::kBadArgument) == 1);
  CHECK(s.slot.count(abi_codes::kRegLimit) == 0);
}

TEST_CASE("A plugin diagnostic names its plugin", "[cap:plugin-api][req:Diagnostics from plugins]") {
  // Regression: the origin `plugin:<id>@<version>` was dropped when the
  // record left the plugin area.
  const bool compat = GENERATE(true, false);
  AbiSession s{compat};
  const hf_command_desc desc = command("warn", &emit_one, const_cast<hf_host_api*>(&s.host()));  // NOLINT
  REQUIRE(s.in_init([&] { return s.host().register_command(s.ctx(), &desc); }) == HF_OK);
  const auto r = s.session.run("viafix::warn");
  REQUIRE(r.ok());
  REQUIRE(has_code(r, "PLUGIN-DIAG-001"));
  for (const auto& d : r.diagnostics) {
    if (d.code == "PLUGIN-DIAG-001") {
      CHECK(d.severity == hefesto::diag::Severity::warning);
      CHECK(d.text.starts_with("plugin:org.example.viafix@1.2.0: "));
      CHECK(d.text.find("DRC-RULE-001") != std::string::npos);
    }
  }
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The C++20 wrapper hefesto/plugin.hpp and the hello samples, through the in-process fake host (m13-plugins
// tasks 4.1, 4.2, 10.1, 10.2). The fixtures and samples are linked as static built-ins
// (hf_plugin_entry_<prefix>, -DHF_BUILTIN_PREFIX), so no loader is involved.

#include <catch2/catch_test_macros.hpp>

#include <hefesto/plugin.hpp>

#include "fake_host.hpp"

#include <string>

extern "C" hf_status hf_plugin_entry_thrower(const hf_host_api* host, hf_plugin_api* out);
extern "C" hf_status hf_plugin_entry_hello(const hf_host_api* host, hf_plugin_api* out);
extern "C" hf_status hf_plugin_entry_hellocpp(const hf_host_api* host, hf_plugin_api* out);

using hefesto::sdk_test::FakeHost;
using hefesto::sdk_test::string_value;

namespace {

void require_plugin_api(const hf_plugin_api& api) {
  REQUIRE(api.struct_size == sizeof(hf_plugin_api));
  REQUIRE(api.struct_size >= HF_PLUGIN_API_SIZE_1_0);
  REQUIRE(api.api_major == HF_API_VERSION_MAJOR);
  REQUIRE(api.api_minor == HF_API_VERSION_MINOR);
  REQUIRE(api.build_id == HF_API_BUILD_ID);
  REQUIRE(api.init != nullptr);
  REQUIRE(api.shutdown != nullptr);
  REQUIRE(api.release != nullptr);
}

}  // namespace

TEST_CASE("Exception at the boundary: a throwing handler becomes HF_E_INTERNAL with what() as a diagnostic",
          "[cap:plugin-api][req:Stable C ABI][req:Header-only C++20 wrapper][PLUGIN-ABI-04]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_thrower) == HF_OK);
  require_plugin_api(host.plugin());

  REQUIRE(host.call("boom", {}) == HF_E_INTERNAL);
  REQUIRE(host.diagnostics.size() == 1);
  CHECK(host.diagnostics[0].severity == HF_SEVERITY_ERROR);
  CHECK(host.diagnostics[0].code == "THROWER-EXCEPTION-001");
  CHECK(host.diagnostics[0].text == "boom");

  host.diagnostics.clear();
  REQUIRE(host.call("opaque", {}) == HF_E_INTERNAL);  // not a std::exception
  REQUIRE(host.diagnostics.size() == 1);
  CHECK(host.diagnostics[0].text == "unknown exception");

  std::string text;
  REQUIRE(host.call("ok", {}, &text) == HF_OK);  // the plugin keeps working
  CHECK(text == "1");
}

TEST_CASE("hello-c: hf_plugin_entry registers hello::greet, which returns hi <name> and a diagnostic",
          "[cap:plugin-sdk][req:Sample plugins][PLUGIN-ABI-01]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_hello) == HF_OK);
  require_plugin_api(host.plugin());
  const auto* greet = host.find("greet");
  REQUIRE(greet != nullptr);
  CHECK(greet->flags == 0u);
  REQUIRE(greet->arg_names == std::vector<std::string>{"name"});
  CHECK(greet->arg_types[0] == HF_ARG_STRING);
  CHECK(greet->arg_required[0] == 1u);

  std::string text;
  REQUIRE(host.call("greet", {string_value("ada")}, &text) == HF_OK);
  CHECK(text == "hi ada");
  CHECK(host.last_result_kind_ == HF_VALUE_STRING);
  REQUIRE(host.diagnostics.size() == 1);
  CHECK(host.diagnostics[0].code == "HELLO-GREET-001");
  CHECK(host.diagnostics[0].severity == HF_SEVERITY_INFO);
}

TEST_CASE("hello-cpp: the wrapper builds the same command with RAII and hf::Result",
          "[cap:plugin-sdk][req:Sample plugins][cap:plugin-api][req:Header-only C++20 wrapper]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_hellocpp) == HF_OK);
  require_plugin_api(host.plugin());
  const auto* greet = host.find("greet");
  REQUIRE(greet != nullptr);
  REQUIRE(greet->arg_names == std::vector<std::string>{"name"});
  CHECK(greet->arg_required[0] == 1u);

  std::string text;
  REQUIRE(host.call("greet", {string_value("ada")}, &text) == HF_OK);
  CHECK(text == "hi ada");
  REQUIRE(host.diagnostics.size() == 1);
  CHECK(host.diagnostics[0].code == "HELLOCPP-GREET-001");
}

TEST_CASE("Registrations outside init are refused by the host and reported by the wrapper",
          "[cap:plugin-api][req:Header-only C++20 wrapper]") {
  FakeHost host;
  REQUIRE(host.load(&hf_plugin_entry_hellocpp) == HF_OK);
  const std::size_t before = host.commands.size();
  // Re-running init outside the registration window: the host answers HF_E_STATE, the wrapper passes it on.
  REQUIRE(host.plugin().init(host.ctx(), host.plugin().user) == HF_E_STATE);
  CHECK(host.commands.size() == before);
}

TEST_CASE("hf::Result carries a value or a status with diagnostics", "[cap:plugin-api][req:Header-only C++20 wrapper]") {
  hf::Result<int> ok(7);
  CHECK(ok.ok());
  CHECK(ok.value() == 7);
  CHECK(ok.status() == hf::Status::ok);

  auto bad = hf::Result<int>::error(hf::Status::io, "X-Y-001", "text");
  CHECK_FALSE(bad.ok());
  CHECK(bad.status() == hf::Status::io);
  REQUIRE(bad.diagnostics().size() == 1);
  CHECK(bad.diagnostics()[0].code == "X-Y-001");

  // A failed Result never reports success, even when built from Status::ok.
  hf::Result<int> odd(hf::Status::ok);
  CHECK_FALSE(odd.ok());
  CHECK(odd.status() == hf::Status::internal);

  hf::Result<void> v;
  CHECK(v.ok());
  CHECK(hf::Result<void>::error(hf::Status::ok, "A-B-001", "t").status() == hf::Status::internal);
}

TEST_CASE("hf::Value converts to the hf_value kinds", "[cap:plugin-api][req:Header-only C++20 wrapper]") {
  CHECK(hf::Value().kind() == HF_VALUE_NONE);
  CHECK(hf::Value(1).kind() == HF_VALUE_INT);
  CHECK(hf::Value(std::int64_t{1}).kind() == HF_VALUE_INT);
  CHECK(hf::Value(2.0).kind() == HF_VALUE_DOUBLE);
  CHECK(hf::Value(true).kind() == HF_VALUE_BOOL);
  CHECK(hf::Value("s").kind() == HF_VALUE_STRING);
  CHECK(hf::Value(hf::Value::List{1, "a"}).kind() == HF_VALUE_LIST);

  const hf::detail::OwnedValue owned(hf::Value(hf::Value::List{hf::Value(1), hf::Value("ab"), hf::Value(true)}));
  const hf_value& root = owned.root();
  REQUIRE(root.kind == HF_VALUE_LIST);
  REQUIRE(root.count == 3);
  CHECK(root.items[0].i == 1);
  CHECK(hf::view(root.items[1].s) == "ab");
  CHECK(root.items[2].kind == HF_VALUE_BOOL);
  CHECK(root.items[2].i == 1);
}

TEST_CASE("CommandBuilder records the schema: types, required arguments and defaults",
          "[cap:plugin-api][req:Header-only C++20 wrapper][req:Plugin commands in the command API]") {
  struct Schema final : hf::Plugin {
    Schema() : hf::Plugin("schema") {}
    hf::Result<void> init(hf::Host& host) override {
      return add(host, hf::CommandBuilder("all")
                           .mutates()
                           .arg_int("i")
                           .arg_double("d", 0.5)
                           .arg_string("s", "x")
                           .arg_bool("b", true)
                           .arg_coord("c")
                           .arg_layer("l")
                           .arg_cell("cell")
                           .arg_enum("e", {"a", "b"}, "a")
                           .handler([](hf::Host&, const hf::Call& call) -> hf::Result<hf::Value> {
                             return hf::Value(call.integer("i") + static_cast<std::int64_t>(call.real("d") * 2));
                           }));
    }
  };
  FakeHost host;
  REQUIRE(host.load(&hf::detail::Entry<Schema>::entry) == HF_OK);
  const auto* all = host.find("all");
  REQUIRE(all != nullptr);
  CHECK(all->flags == HF_COMMAND_MUTATES);
  CHECK(all->arg_names == std::vector<std::string>{"i", "d", "s", "b", "c", "l", "cell", "e"});
  CHECK(all->arg_types == std::vector<std::int32_t>{HF_ARG_INT, HF_ARG_DOUBLE, HF_ARG_STRING, HF_ARG_BOOL,
                                                    HF_ARG_COORD, HF_ARG_LAYER, HF_ARG_CELL, HF_ARG_ENUM});
  CHECK(all->arg_required == std::vector<std::uint32_t>{1, 0, 0, 0, 1, 1, 1, 0});

  using namespace hefesto::sdk_test;
  std::string text;
  const std::vector<hf_value> args{int_value(3), double_value(1.5), string_value("x"), int_value(1),
                                   int_value(0),  string_value("m1"), string_value("top"), string_value("a")};
  REQUIRE(host.call("all", args, &text) == HF_OK);
  CHECK(text == "6");
}

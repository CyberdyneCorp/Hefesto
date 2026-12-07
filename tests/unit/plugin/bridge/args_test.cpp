// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Named-argument parsing of plugin commands (capability plugin-api,
// requirements "Plugin command arguments and results", "Plugin input
// limits"; Q-PLUGIN-12, Q-PLUGIN-16). Owner: CMD (m13-plugins task 8.2).

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string>
#include <vector>

#include "bridge/plugin_session.hpp"
#include "hefesto/plugin/bridge/args.hpp"
#include "hefesto/plugin/bridge/codes.hpp"

namespace {

using hefesto::plugin::bridge::ArgSpec;
using hefesto::plugin::bridge::ArgType;
using hefesto::plugin::bridge::ArgValue;
using hefesto::plugin::bridge::ParseContext;
using hefesto::plugin::bridge::Schema;
using hefesto::plugin::bridge::parse_args;
using hefesto::plugin::test::PluginSession;
namespace codes = hefesto::plugin::bridge::codes;

Schema one(ArgType type, std::vector<std::string> enums = {}) {
  return Schema{{ArgSpec{"v", type, true, std::nullopt, std::move(enums)}}};
}

hefesto::diag::Outcome<hefesto::plugin::bridge::ArgList> parse(const Schema& schema, std::vector<std::string> words,
                                                                 const ParseContext& context = {}) {
  return parse_args(schema, words, context);
}

void refused(const Schema& schema, std::vector<std::string> words, const std::string& naming,
             const ParseContext& context = {}) {
  const auto r = parse(schema, std::move(words), context);
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == codes::kBadArgument);
  CHECK(r.error().text.find(naming) != std::string::npos);
}

ArgValue value_of(const Schema& schema, std::vector<std::string> words, const ParseContext& context = {}) {
  auto r = parse(schema, std::move(words), context);
  INFO((r.ok() ? std::string{} : r.error().text));
  REQUIRE(r.ok());
  REQUIRE(r.value().front().has_value());
  return *r.value().front();
}

}  // namespace

TEST_CASE("int arguments", "[cap:plugin-api][req:Plugin command arguments and results]") {
  CHECK(std::get<std::int64_t>(value_of(one(ArgType::integer), {"-v", "-42"}).data) == -42);
  CHECK(std::get<std::int64_t>(value_of(one(ArgType::integer), {"-v", "9223372036854775807"}).data) == INT64_MAX);
  refused(one(ArgType::integer), {"-v", "9223372036854775808"}, "-v");
  refused(one(ArgType::integer), {"-v", "1.5"}, "-v");
  refused(one(ArgType::integer), {"-v", "+1"}, "-v");
  refused(one(ArgType::integer), {"-v", ""}, "-v");
}

TEST_CASE("double arguments", "[cap:plugin-api][req:Plugin command arguments and results]") {
  CHECK(std::get<double>(value_of(one(ArgType::real), {"-v", "0.34"}).data) == 0.34);
  CHECK(std::get<double>(value_of(one(ArgType::real), {"-v", "-1e3"}).data) == -1000.0);
  for (const char* bad : {"inf", "nan", "1e999", "0x1p3", " 1", "abc", ""}) {
    INFO(bad);
    refused(one(ArgType::real), {"-v", bad}, "-v");
  }
}

TEST_CASE("string arguments", "[cap:plugin-api][req:Plugin command arguments and results]") {
  CHECK(std::get<std::string>(value_of(one(ArgType::string), {"-v", "a b {c}"}).data) == "a b {c}");
  refused(one(ArgType::string), {"-v", std::string{"a\0b", 3}}, "-v");
  refused(one(ArgType::string), {"-v", "\xC3\x28"}, "-v");
}

TEST_CASE("bool arguments", "[cap:plugin-api][req:Plugin command arguments and results]") {
  for (const char* yes : {"1", "true", "YES", "On"}) {
    CHECK(std::get<bool>(value_of(one(ArgType::boolean), {"-v", yes}).data));
  }
  for (const char* no : {"0", "false", "no", "OFF"}) {
    CHECK_FALSE(std::get<bool>(value_of(one(ArgType::boolean), {"-v", no}).data));
  }
  refused(one(ArgType::boolean), {"-v", "t"}, "-v");
  refused(one(ArgType::boolean), {"-v"}, "has no value");  // a bare -name is an error, also for bool
}

TEST_CASE("enum arguments", "[cap:plugin-api][req:Plugin command arguments and results]") {
  const Schema schema = one(ArgType::enumeration, {"fast", "slow"});
  CHECK(std::get<std::string>(value_of(schema, {"-v", "slow"}).data) == "slow");
  refused(schema, {"-v", "Slow"}, "-v");
}

TEST_CASE("coord, layer and cell arguments use the session", "[cap:plugin-api][req:Plugin command arguments and results]") {
  const bool compat = GENERATE(true, false);
  PluginSession s{compat};
  s.edit_new("inv");
  const ParseContext context{&s.editor(), compat};
  // The box coordinate syntax: internal units with an `i` suffix.
  CHECK(std::get<std::int64_t>(value_of(one(ArgType::coord), {"-v", "40i"}, context).data) == 40);
  refused(one(ArgType::coord), {"-v", "abc"}, "-v", context);
  // Layer names resolve like a paint command's, and are passed by long name.
  CHECK(std::get<std::string>(value_of(one(ArgType::layer), {"-v", "m1"}, context).data) == "metal1");
  refused(one(ArgType::layer), {"-v", "nosuchlayer"}, "-v", context);
  CHECK(std::get<std::string>(value_of(one(ArgType::cell), {"-v", "inv"}, context).data) == "inv");
  refused(one(ArgType::cell), {"-v", "missing"}, "-v", context);
  // Without a session there is no technology or cell library.
  refused(one(ArgType::layer), {"-v", "metal1"}, "-v");
  refused(one(ArgType::cell), {"-v", "inv"}, "-v");
}

TEST_CASE("Repeated argument", "[cap:plugin-api][req:Plugin command arguments and results]") {
  const Schema schema{{ArgSpec{"layer", ArgType::string, true, std::nullopt, {}}}};
  refused(schema, {"-layer", "metal1", "-layer", "metal2"}, "-layer");
}

TEST_CASE("Unknown, value-less and missing arguments", "[cap:plugin-api][req:Plugin command arguments and results]") {
  const Schema schema{{ArgSpec{"a", ArgType::integer, true, std::nullopt, {}},
                       ArgSpec{"b", ArgType::integer, false, std::string{"7"}, {}},
                       ArgSpec{"c", ArgType::integer, false, std::nullopt, {}}}};
  refused(schema, {"-a", "1", "-z", "2"}, "-z");
  refused(schema, {"1"}, "\"1\"");  // positional words are not accepted
  refused(schema, {"-a"}, "-a");
  refused(schema, {"-b", "2"}, "-a");  // required
  const auto r = parse(schema, {"-a", "1"});
  REQUIRE(r.ok());
  CHECK(std::get<std::int64_t>(r.value()[1]->data) == 7);  // the default applied
  CHECK_FALSE(r.value()[2].has_value());                   // optional, no default
}

TEST_CASE("One string argument is capped at 1 MiB", "[cap:plugin-api][req:Plugin input limits]") {
  // This layer reads no magic-compat setting, so one run covers both modes; the session-level
  // tests run the same caps in each mode.
  const Schema schema = one(ArgType::string);
  const std::string at(hefesto::plugin::bridge::kMaxStringArgBytes, 'x');
  CHECK(std::get<std::string>(value_of(schema, {"-v", at}).data).size() == at.size());
  refused(schema, {"-v", at + "x"}, "1 MiB");
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Struct versioning and string checks of the C ABI (m13-plugins tasks.md
// 3.2): read_struct within struct_size, defaults beyond, arrays by stride,
// and one test per refusal of check_str. Owner: ABI.

#include <array>
#include <cstddef>
#include <cstring>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "abi/test_slot.hpp"
#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/abi/struct_reader.hpp"

using namespace hefesto::plugin;

#define ABI_TAGS "[cap:plugin-api][req:Stable C ABI]"
#define LIMIT_TAGS "[cap:plugin-api][req:Plugin input limits]"

namespace {

// The scenario's host-side hf_check_desc of API 1.3: 64 bytes, max_markers
// at offset 48. API 1.0's version ended at 48.
struct CheckDesc13 {
  std::uint32_t struct_size;
  std::uint32_t flags;
  hf_str id;
  hf_str title;
  std::uint64_t reserved;
  std::uint64_t max_markers;  // added in 1.3; default 0 = no limit
  std::uint64_t reserved2;
};
static_assert(sizeof(CheckDesc13) == 64 && offsetof(CheckDesc13, max_markers) == 48);

}  // namespace

TEST_CASE("Older plugin, newer struct", ABI_TAGS "[PLUGIN-ABI-02]") {
  // The plugin's memory: a 48-byte 1.0 struct followed by unrelated bytes
  // that a host reading past struct_size would take for max_markers.
  std::array<unsigned char, 64> plugin_memory{};
  plugin_memory.fill(0xAB);
  const std::uint32_t size = 48;
  std::memcpy(plugin_memory.data(), &size, sizeof size);
  const std::uint32_t flags = 7;
  std::memcpy(plugin_memory.data() + 4, &flags, sizeof flags);

  const auto read = abi::read_struct<CheckDesc13>(plugin_memory.data());
  REQUIRE(read.has_value());
  CHECK(read->struct_size == 48);
  CHECK(read->flags == 7);
  CHECK(read->max_markers == 0);  // the default, not 0xABAB...
  CHECK(read->reserved2 == 0);
}

TEST_CASE("a newer plugin's longer struct is cut to what the host knows", ABI_TAGS) {
  struct Longer {
    hf_rect rect;
    std::uint64_t future;
  };
  Longer longer{};
  longer.rect = hf_rect{sizeof(Longer), 0, 1, 2, 3, 4};
  longer.future = 99;
  const auto read = abi::read_struct<hf_rect>(&longer);
  REQUIRE(read.has_value());
  CHECK(read->struct_size == sizeof(Longer));
  CHECK(read->x0 == 1);
  CHECK(read->y1 == 4);
}

TEST_CASE("read_struct refuses a null pointer and a struct_size below 4 bytes", ABI_TAGS) {
  CHECK_FALSE(abi::read_struct<hf_rect>(nullptr).has_value());
  for (std::uint32_t size = 0; size < 4; ++size) {
    INFO(size);
    hf_rect r{};
    r.struct_size = size;
    CHECK_FALSE(abi::read_struct<hf_rect>(&r).has_value());
  }
  hf_rect four{};
  four.struct_size = 4;
  four.x0 = 5;
  const auto read = abi::read_struct<hf_rect>(&four);
  REQUIRE(read.has_value());
  CHECK(read->x0 == 0);  // beyond struct_size: default
}

TEST_CASE("A struct_size that cuts through a field leaves the field at its default", ABI_TAGS) {
  // Regression (fuzz_plugin_abi_desc crash): a struct_size ending inside the
  // enum_values pointer used to copy its low bytes, giving the host a wild
  // pointer. The cut field now reads as null, in both magic-compat modes (the
  // reader takes no mode).
  const bool compat = GENERATE(true, false);
  INFO("magic-compat " << compat);
  const std::array<hf_str, 1> values{hf_str{"fast", 4}};
  hf_arg_desc arg{};
  arg.enum_count = 1;
  arg.enum_values = values.data();
  const std::size_t offset = offsetof(hf_arg_desc, enum_values);
  for (std::size_t cut = 1; cut < sizeof(void*); ++cut) {
    INFO("struct_size " << offset + cut);
    arg.struct_size = static_cast<std::uint32_t>(offset + cut);
    const auto read = abi::read_struct<hf_arg_desc>(&arg);
    REQUIRE(read.has_value());
    CHECK(read->struct_size == arg.struct_size);
    CHECK(read->enum_count == 1);
    CHECK(read->enum_values == nullptr);
  }
  arg.struct_size = static_cast<std::uint32_t>(offset + sizeof(void*));
  CHECK(abi::read_struct<hf_arg_desc>(&arg)->enum_values == values.data());
  CHECK(abi::readable_bytes<hf_rect>(12) == 8);
  CHECK(abi::readable_bytes<hf_rect>(4) == 0);
  CHECK(abi::readable_bytes<hf_rect>(1000) == sizeof(hf_rect));
}

TEST_CASE("arrays of structs are read with the first element's stride", ABI_TAGS) {
  std::array<hf_point, 3> points{};
  for (std::size_t i = 0; i < points.size(); ++i) {
    points[i] = hf_point{sizeof(hf_point), 0, static_cast<std::int64_t>(i), static_cast<std::int64_t>(10 * i)};
  }
  const auto read = abi::read_struct_array<hf_point>(points.data(), points.size(), "points");
  REQUIRE(read.ok());
  REQUIRE(read.value().size() == 3);
  CHECK(read.value()[2].y == 20);

  SECTION("null pointer with a count") {
    const auto bad = abi::read_struct_array<hf_point>(nullptr, 1, "points");
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.error().code == "PLUGIN-REG-005");
  }
  SECTION("stride below 4") {
    points[0].struct_size = 2;
    const auto bad = abi::read_struct_array<hf_point>(points.data(), points.size(), "points");
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.error().code == "PLUGIN-REG-005");
  }
  SECTION("differing sizes") {
    points[1].struct_size = 16;
    const auto bad = abi::read_struct_array<hf_point>(points.data(), points.size(), "points");
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.error().code == "PLUGIN-REG-005");
    CHECK(bad.error().text.find("points") != std::string::npos);
  }
  SECTION("empty") {
    CHECK(abi::read_struct_array<hf_point>(nullptr, 0, "points").value().empty());
  }
}

TEST_CASE("check_str accepts UTF-8 and refuses each malformed form", ABI_TAGS) {
  using abi::check_str;
  CHECK(check_str(abi::to_hf_str("viafix ✓"), 64).value() == "viafix ✓");
  CHECK(check_str(hf_str{nullptr, 0}, 64).value().empty());

  struct Bad {
    std::string bytes;
    const char* why;
  };
  for (const auto& [bytes, why] : {Bad{std::string{"a\0b", 3}, "embedded NUL"},
                                   Bad{"\xC0\xAF", "not valid UTF-8"},           // overlong '/'
                                   Bad{"\xED\xA0\x80", "not valid UTF-8"},       // surrogate U+D800
                                   Bad{"\xF4\x90\x80\x80", "not valid UTF-8"},   // above U+10FFFF
                                   Bad{"\xE2\x82", "not valid UTF-8"},           // truncated
                                   Bad{"\x80", "not valid UTF-8"},               // stray continuation
                                   Bad{"\xFF", "not valid UTF-8"}}) {
    INFO(why);
    const auto r = check_str(hf_str{bytes.data(), bytes.size()}, 64, "name");
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == "PLUGIN-REG-005");
    CHECK(r.error().text.find(why) != std::string::npos);
    CHECK(abi::status_of(r.error()) == HF_E_INVALID_ARG);
  }
  const auto null_data = check_str(hf_str{nullptr, 3}, 64, "name");
  REQUIRE_FALSE(null_data.ok());
  CHECK(null_data.error().code == "PLUGIN-REG-005");
}

TEST_CASE("descriptor strings are capped at 4 KiB and help texts at 64 KiB", LIMIT_TAGS) {
  const bool magic_compat = GENERATE(true, false);
  test::TestSlot slot{magic_compat};  // the caps do not depend on the mode
  INFO("magic-compat " << magic_compat << " (slot " << slot->compat.magic_compat << ")");
  for (const std::size_t cap : {abi::kMaxDescriptorString, abi::kMaxHelpText, abi::kMaxStringArgument}) {
    INFO(cap);
    const std::string at(cap, 'a');
    const std::string past(cap + 1, 'a');
    CHECK(abi::check_str(abi::to_hf_str(at), cap).ok());
    const auto r = abi::check_str(abi::to_hf_str(past), cap);
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == "PLUGIN-REG-004");
    CHECK(abi::status_of(r.error()) == HF_E_LIMIT);
  }
  // A huge length is refused before any byte is read.
  CHECK(abi::check_str(hf_str{nullptr, ~std::uint64_t{0}}, abi::kMaxDescriptorString).error().code ==
        "PLUGIN-REG-004");
}

TEST_CASE("String value without struct_size", ABI_TAGS) {
  // Q-PLUGIN-30: hf_str is the one boundary type without struct_size (the
  // C11 side is checked by the header compile matrix's static asserts).
  static_assert(sizeof(hf_str) == 16);
  static_assert(offsetof(hf_str, data) == 0);
  static_assert(offsetof(hf_str, len) == 8);
  const hf_str s{"abc", 3};
  CHECK(std::string(s.data, s.len) == "abc");
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The crash raw record and its validation (capability
// hefesto-product-operations "Operations input limits", "Crash report
// storage and preview"; openspec/changes/m13-operations tasks.md 5.1;
// Q-TAPEOUT-153). The limits do not read magic-compat: the same in both modes.
//
// Owner: CRASH.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstring>
#include <span>
#include <vector>

#include "hefesto/ops/crash/codes.hpp"
#include "hefesto/ops/crash/raw_record.hpp"

namespace crash = hefesto::ops::crash;

#define LIMIT_TAGS "[cap:hefesto-product-operations][req:Operations input limits]"

namespace {

std::vector<std::byte> bytes_of(const crash::RawRecord& record) {
  std::vector<std::byte> out(sizeof record);
  std::memcpy(out.data(), &record, sizeof record);
  return out;
}

std::string code_of(std::span<const std::byte> bytes) {
  const auto r = crash::validate_raw(bytes);
  return r.ok() ? std::string{} : r.error().code;
}

}  // namespace

TEST_CASE("a crash raw record is exactly 16 KiB", LIMIT_TAGS) {
  STATIC_REQUIRE(sizeof(crash::RawRecord) == 16384);
  const auto good = bytes_of(crash::synthetic_record());
  CHECK(crash::validate_raw(good).ok());
  for (const std::size_t size : {std::size_t{0}, std::size_t{1}, std::size_t{16383}, std::size_t{16385}}) {
    INFO(size);
    std::vector<std::byte> other(size);
    if (size > 0) {
      std::memcpy(other.data(), good.data(), std::min(size, good.size()));  // data() is null when empty (UBSan)
    }
    CHECK(code_of(other) == crash::codes::kRawSize);
  }
  const auto r = crash::validate_raw(std::vector<std::byte>(16385));
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().text.find("16384") != std::string::npos);  // names the limit
}

TEST_CASE("a raw record with a wrong magic is discarded", LIMIT_TAGS) {
  auto record = crash::synthetic_record();
  record.body.header.magic = 0xDEADBEEF;
  CHECK(code_of(bytes_of(record)) == crash::codes::kRawMagic);
}

TEST_CASE("a raw record with a wrong version, process, kind or count is discarded", LIMIT_TAGS) {
  const auto check = [](auto&& mutate) {
    auto record = crash::synthetic_record();
    mutate(record.body.header);
    CHECK(code_of(bytes_of(record)) == crash::codes::kRawVersion);
  };
  check([](crash::RawHeader& h) { h.version = 2; });
  check([](crash::RawHeader& h) { h.process = 3; });
  check([](crash::RawHeader& h) { h.kind = 0; });
  check([](crash::RawHeader& h) { h.kind = 8; });
  check([](crash::RawHeader& h) { h.frame_count = 129; });
  check([](crash::RawHeader& h) { h.module_count = 65; });
  check([](crash::RawHeader& h) { h.code_count = 33; });
}

TEST_CASE("validation ends every fixed string inside its array", LIMIT_TAGS) {
  auto record = crash::synthetic_record();
  record.body.modules[0].name.fill('x');
  record.body.header.app_version.fill('y');
  const auto r = crash::validate_raw(bytes_of(record));
  REQUIRE(r.ok());
  CHECK(r.value().body.modules[0].name.back() == '\0');
  CHECK(r.value().body.header.app_version.back() == '\0');
}

TEST_CASE("the empty record carries the magic and version", LIMIT_TAGS) {
  const auto record = crash::empty_record();
  CHECK(record.body.header.magic == crash::kRawMagic);
  CHECK(record.body.header.version == crash::kRawVersion);
  CHECK(record.body.header.frame_count == 0);
}

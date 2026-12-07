// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// HF_API_BUILD_ID is the FNV-1a 64 hash of hefesto/plugin.h with CR bytes
// dropped and the `#define HF_API_BUILD_ID` line blanked (Q-PLUGIN-9;
// m13-plugins design D5, cmake/plugin_build_id.cmake). Recomputed here in
// C++ to check the CMake limb arithmetic. Owner: ABI.

#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "hefesto/plugin.h"

#define PROVISIONAL_TAGS "[cap:plugin-api][req:Provisional API before Desktop 1.0]"

namespace {

std::uint64_t fnv1a64(const std::string& bytes) {
  std::uint64_t h = 0xcbf29ce484222325ULL;
  for (const char c : bytes) {
    h ^= static_cast<unsigned char>(c);
    h *= 0x100000001b3ULL;
  }
  return h;
}

std::string normalized_header() {
  std::ifstream in(std::string{HEFESTO_SOURCE_DIR} + "/src/sdk/include/hefesto/plugin.h", std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  std::string text;
  for (const char c : buffer.str()) {
    if (c != '\r') {
      text += c;
    }
  }
  std::string out;
  std::istringstream lines(text);
  std::string line;
  bool first = true;
  while (std::getline(lines, line)) {
    if (!first) {
      out += '\n';
    }
    first = false;
    out += line.starts_with("#define HF_API_BUILD_ID") ? std::string{} : line;
  }
  if (!text.empty() && text.back() == '\n') {
    out += '\n';
  }
  return out;
}

}  // namespace

TEST_CASE("HF_API_BUILD_ID is the FNV-1a 64 hash of plugin.h", PROVISIONAL_TAGS) {
  CHECK(fnv1a64("") == 0xcbf29ce484222325ULL);
  CHECK(fnv1a64("a") == 0xaf63dc4c8601ec8cULL);  // FNV reference vector
  const std::string header = normalized_header();
  REQUIRE(header.find("HF_API_PROVISIONAL 1") != std::string::npos);
  CHECK(header.find("#define HF_API_BUILD_ID") == std::string::npos);
  CHECK(fnv1a64(header) == HF_API_BUILD_ID);
}

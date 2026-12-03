// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// m13-tapeout-sealring scaffold (tasks.md 3.1, 3.2): the tapeout code area,
// CORE-NOTIMPL-011, the TAPEOUT-SEALRING codes of design D9, every public
// header compiling on its own, and the round-2 contracts answering the
// shared not-implemented code.
//
// Owner: SCAFFOLD.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "hefesto/diag/codes.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/ihp/ihp.hpp"

namespace diag = hefesto::diag;
namespace sr = hefesto::tapeout::sealring;

std::vector<std::string>& sealring_headers_compiled_alone();
std::vector<std::string>& sealring_headers_compiled_alone() {
  static std::vector<std::string> headers;
  return headers;
}

TEST_CASE("CORE-NOTIMPL-011 and the tapeout code area are declared", "[m13-tapeout-sealring-scaffold]") {
  const auto code = diag::find_code("CORE-NOTIMPL-011");
  REQUIRE(code.has_value());
  CHECK(code->severity == diag::Severity::error);
  CHECK(diag::codes::kTapeoutNotImplemented == "CORE-NOTIMPL-011");
  const auto area = diag::find_code_area("tapeout");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "TAPEOUT");
  CHECK(area->doc == "docs/diagnostics/codes/tapeout.md");
}

TEST_CASE("the TAPEOUT-SEALRING codes of design D9 are declared", "[m13-tapeout-sealring-scaffold]") {
  namespace c = sr::codes;
  for (const auto code : {c::kUsage, c::kUnknownRecipe, c::kSize, c::kTemplateMissing, c::kIhpScripts,
                          c::kOutputExists, c::kSealedExists, c::kProgramRing, c::kLimit, c::kWriteFailed}) {
    INFO(code);
    const auto info = diag::find_code(code);
    REQUIRE(info.has_value());
    CHECK(info->severity == diag::Severity::error);
  }
  const auto warning = diag::find_code(c::kMisaligned);
  REQUIRE(warning.has_value());
  CHECK(warning->severity == diag::Severity::warning);
}

TEST_CASE("every sealring header compiles on its own", "[m13-tapeout-sealring-scaffold]") {
  const std::filesystem::path root = std::filesystem::path{HEFESTO_SOURCE_DIR} / "src/core/include";
  std::vector<std::string> expected;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "hefesto/tapeout/sealring")) {
    if (entry.path().extension() == ".hpp") {
      expected.push_back(entry.path().lexically_relative(root).generic_string());
    }
  }
  std::vector<std::string> compiled = sealring_headers_compiled_alone();
  std::sort(expected.begin(), expected.end());
  std::sort(compiled.begin(), compiled.end());
  CHECK_FALSE(expected.empty());
  CHECK(compiled == expected);
}

TEST_CASE("the round-2 IHP contract answers CORE-NOTIMPL-011", "[m13-tapeout-sealring-scaffold]") {
  const auto side = sr::ihp::ihp_side_cell(21600, "");
  REQUIRE_FALSE(side.ok());
  CHECK(side.error().code == "CORE-NOTIMPL-011");
  const auto corner = sr::ihp::ihp_corner_cell();
  REQUIRE_FALSE(corner.ok());
  CHECK(corner.error().code == "CORE-NOTIMPL-011");
}

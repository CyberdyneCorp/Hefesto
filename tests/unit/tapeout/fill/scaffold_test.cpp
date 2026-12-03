// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// m13-tapeout-fill scaffold (tasks.md 2.1, 2.2): the tapeout code area and
// CORE-NOTIMPL-011, every TAPEOUT-FILLGEN and TAPEOUT-DENSITY code of design
// D19 with its severity, every public fill header compiling on its own, and
// the D4 / area-contract stubs answering CORE-NOTIMPL-011 or their
// documented scaffold value. The owners replace the stub checks with their
// requirement tests as the stubs go away.
//
// Owner: SCAFFOLD.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/codes.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/fill.hpp"
#include "hefesto/tapeout/fill/native/native.hpp"
#include "hefesto/tapeout/fill/obstruct/obstruct.hpp"
#include "hefesto/tapeout/fill/paint/painted.hpp"
#include "hefesto/tapeout/fill/report/report.hpp"
#include "hefesto/tapeout/fill/sky130/tiled.hpp"

namespace diag = hefesto::diag;
namespace fill = hefesto::tapeout::fill;

std::vector<std::string>& fill_headers_compiled_alone();
std::vector<std::string>& fill_headers_compiled_alone() {
  static std::vector<std::string> headers;
  return headers;
}

namespace {

constexpr std::string_view kNotImplemented = "CORE-NOTIMPL-011";

// Design D19 with the severities of the scaffold prompt (tasks.md 2.2).
constexpr std::pair<std::string_view, diag::Severity> kD19[] = {
    {fill::codes::kNoRecipe, diag::Severity::error},
    {fill::codes::kInvalidRecipeFile, diag::Severity::error},
    {fill::codes::kFillLimit, diag::Severity::error},
    {fill::codes::kOffOriginClamp, diag::Severity::warning},
    {fill::codes::kVendorAbstract, diag::Severity::warning},
    {fill::codes::kFillCancelled, diag::Severity::error},
    {fill::codes::kWindowBelowMinimum, diag::Severity::warning},
    {fill::codes::kFillStale, diag::Severity::warning},
    {fill::codes::kFillWrite, diag::Severity::error},
    {fill::codes::kGfDiffPolyFill, diag::Severity::warning},
    {fill::codes::kLayoutTooSmall, diag::Severity::error},
    {fill::codes::kInvalidRuleFile, diag::Severity::error},
    {fill::codes::kBoundaryFallback, diag::Severity::info},
    {fill::codes::kIhpBoundaryMismatch, diag::Severity::warning},
    {fill::codes::kDensityViolation, diag::Severity::error},
    {fill::codes::kUnmergedVerdict, diag::Severity::warning},
    {fill::codes::kDensityLimit, diag::Severity::error},
    {fill::codes::kNativeNotSignoff, diag::Severity::info},
};

template <typename T>
void check_not_implemented(const diag::Outcome<T>& outcome) {
  REQUIRE_FALSE(outcome.ok());
  CHECK(outcome.error().code == kNotImplemented);
}

}  // namespace

TEST_CASE("CORE-NOTIMPL-011 and the tapeout code area are declared",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  const auto code = diag::find_code(kNotImplemented);
  REQUIRE(code.has_value());
  CHECK(code->severity == diag::Severity::error);
  CHECK(diag::codes::kTapeoutNotImplemented == kNotImplemented);
  const auto area = diag::find_code_area("tapeout");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "TAPEOUT");
  CHECK(area->doc == "docs/diagnostics/codes/tapeout.md");
}

TEST_CASE("all 18 fill and density codes of design D19 are declared in the tapeout area",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  const auto area = diag::find_code_area("tapeout");
  REQUIRE(area.has_value());
  std::size_t in_area = 0;
  for (const auto& info : area->codes) {
    if (info.code.starts_with("TAPEOUT-FILLGEN-") || info.code.starts_with("TAPEOUT-DENSITY-")) {
      ++in_area;
    }
  }
  CHECK(in_area == std::size(kD19));
  for (const auto& [name, severity] : kD19) {
    INFO(name);
    const auto code = diag::find_code(name);
    REQUIRE(code.has_value());
    CHECK(code->severity == severity);
    CHECK_FALSE(code->summary.empty());
  }
}

TEST_CASE("the limit codes name the caps of design D15",
          "[cap:tapeout-fill-and-density][req:Fill and density input limits][m13-tapeout-fill-scaffold]") {
  const auto fill_limit = diag::find_code(fill::codes::kFillLimit);
  REQUIRE(fill_limit.has_value());
  for (const char* cap : {"1 MiB", "256 recipes", "64 layers", "65,536 tiles", "50 M", "10 M"}) {
    INFO(cap);
    CHECK(fill_limit->summary.find(cap) != std::string_view::npos);
  }
  const auto density_limit = diag::find_code(fill::codes::kDensityLimit);
  REQUIRE(density_limit.has_value());
  for (const char* cap : {"1,024 rules", "4,194,304 windows"}) {
    INFO(cap);
    CHECK(density_limit->summary.find(cap) != std::string_view::npos);
  }
}

TEST_CASE("every fill header compiles on its own",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  const std::filesystem::path root = std::filesystem::path{HEFESTO_SOURCE_DIR} / "src/core/include";
  std::vector<std::string> expected;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "hefesto/tapeout/fill")) {
    if (entry.path().extension() == ".hpp") {
      expected.push_back(entry.path().lexically_relative(root).generic_string());
    }
  }
  std::vector<std::string> compiled = fill_headers_compiled_alone();
  std::sort(expected.begin(), expected.end());
  std::sort(compiled.begin(), compiled.end());
  CHECK_FALSE(expected.empty());
  CHECK(compiled == expected);
}

TEST_CASE("the fill API stubs answer CORE-NOTIMPL-011 or their documented values",
          "[cap:tapeout-fill-and-density][req:Fill and density commands][m13-tapeout-fill-scaffold]") {
  const auto no_recipe = fill::generate(fill::FillRequest{});
  REQUIRE_FALSE(no_recipe.ok());
  CHECK(no_recipe.error().code == fill::codes::kNoRecipe);

  check_not_implemented(fill::generate_tiled(fill::FillRequest{}));
  check_not_implemented(fill::generate_painted(fill::FillRequest{}));
  check_not_implemented(fill::generate_native(fill::FillRequest{}));
  check_not_implemented(fill::collect_obstructions(fill::FillRequest{}));
  check_not_implemented(fill::check(fill::DensityRequest{}));
  check_not_implemented(fill::write_reports(fill::DensityReport{}, fill::ReportPaths{}));

  CHECK(fill::tile_grid(hefesto::db::Rect{}, 1000, fill::Clamp{}).empty());
  CHECK(fill::place_window(fill::LayerPlan{}, hefesto::db::Rect{}, fill::Obstructions{}).cells.empty());
  const fill::DensityReport empty_report;
  CHECK(fill::to_json(empty_report).empty());
  CHECK(fill::to_table(empty_report).empty());
  CHECK(fill::to_reference_text(empty_report).empty());
}

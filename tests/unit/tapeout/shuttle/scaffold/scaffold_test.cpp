// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M13 shuttle scaffold (openspec/changes/m13-tapeout-shuttle tasks.md 2.1,
// 2.2): the tapeout code area and CORE-NOTIMPL-011 exist, every shuttle
// header compiles alone (generated translation units, see CMakeLists.txt),
// and every area-contract stub of package/ answers CORE-NOTIMPL-011. The
// owners replace these checks with their requirement tests as the stubs go
// away.
//
// Owner: SCAFFOLD.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/shuttle/codes.hpp"
#include "hefesto/tapeout/shuttle/not_implemented.hpp"
#include "hefesto/tapeout/shuttle/package/archive/manifest.hpp"
#include "hefesto/tapeout/shuttle/package/archive/zip.hpp"
#include "hefesto/tapeout/shuttle/package/export.hpp"
#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"
#include "hefesto/tapeout/shuttle/package/fs/paths.hpp"
#include "hefesto/tapeout/shuttle/package/fs/target.hpp"
#include "hefesto/tapeout/shuttle/package/validate/readiness.hpp"
#include "hefesto/tapeout/shuttle/package/validate/validate.hpp"
#include "hefesto/tapeout/shuttle/package/views/assemble.hpp"
#include "hefesto/tapeout/shuttle/package/views/verilog.hpp"

namespace diag = hefesto::diag;
namespace shuttle = hefesto::tapeout::shuttle;

namespace {

constexpr std::string_view kNotImplemented = "CORE-NOTIMPL-011";

template <typename T>
bool is_not_implemented(const diag::Outcome<T>& outcome) {
  return !outcome.ok() && outcome.error().code == kNotImplemented;
}

}  // namespace

TEST_CASE("CORE-NOTIMPL-011 and the tapeout code area are declared", "[m13-shuttle-scaffold]") {
  const auto code = diag::find_code(kNotImplemented);
  REQUIRE(code.has_value());
  CHECK(code->severity == diag::Severity::error);
  CHECK(diag::codes::kTapeoutNotImplemented == kNotImplemented);
  const auto area = diag::find_code_area("tapeout");
  REQUIRE(area.has_value());
  CHECK(area->prefix == "TAPEOUT");
  CHECK(area->doc == "docs/diagnostics/codes/tapeout.md");
  const auto made = shuttle::not_implemented("shuttle::x");
  CHECK(made.code == kNotImplemented);
  CHECK(made.text == "not implemented yet: shuttle::x");
}

TEST_CASE("the scaffold's TAPEOUT-SHUTTLE codes are declared", "[m13-shuttle-scaffold]") {
  for (const auto c : {shuttle::codes::kSealRingUnavailable, shuttle::codes::kFillUnavailable}) {
    const auto info = diag::find_code(c);
    REQUIRE(info.has_value());
    CHECK(info->severity == diag::Severity::error);
  }
  const auto signoff = diag::find_code(shuttle::codes::kSignoffUnavailable);
  REQUIRE(signoff.has_value());
  CHECK(signoff->severity == diag::Severity::warning);
}

TEST_CASE("every shuttle header compiles alone", "[m13-shuttle-scaffold]") {
  // One generated translation unit per header (tests/unit/tapeout/shuttle/
  // scaffold/CMakeLists.txt); this build compiled them all. The scaffold
  // alone has 20 headers (profile model, codes, ports, package, cmd).
  CHECK(HEFESTO_SHUTTLE_HEADER_COUNT >= 20);
}

TEST_CASE("the package stubs answer CORE-NOTIMPL-011", "[m13-shuttle-scaffold]") {
  const shuttle::ProgramProfile profile;
  hefesto::editor::EditorState editor;
  CHECK(is_not_implemented(shuttle::expand_paths(profile, shuttle::Placeholders{})));
  CHECK(is_not_implemented(shuttle::inspect_target(std::filesystem::path{"out"}, profile)));
  shuttle::AtomicPackageWriter writer{std::filesystem::path{"out"}, shuttle::ManifestHeader{}};
  CHECK(is_not_implemented(writer.write("info.yaml", "x")));
  CHECK(is_not_implemented(writer.commit_manifest()));
  CHECK(writer.written().empty());
  CHECK(is_not_implemented(shuttle::assemble_top(shuttle::AssemblyRequest{}, editor)));
  CHECK(is_not_implemented(shuttle::write_verilog_blackbox("tt_um_x", {}, {})));
  CHECK(is_not_implemented(shuttle::check_gl_power_pins("", "top", {})));
  CHECK(is_not_implemented(shuttle::write_manifest(shuttle::ManifestHeader{}, {})));
  CHECK(is_not_implemented(shuttle::write_zip(std::filesystem::path{"out"}, {}, std::filesystem::path{"a.zip"})));
  const auto report = shuttle::validate_package(profile, std::filesystem::path{"out"});
  REQUIRE(report.messages.size() == 1);
  CHECK(report.messages.front().code == kNotImplemented);
  CHECK_FALSE(report.clean());
  CHECK(is_not_implemented(
      shuttle::build_readiness(profile, report, shuttle::SignoffSummary{}, /*draft=*/false, /*written=*/false)));
  CHECK(is_not_implemented(shuttle::export_package(shuttle::ExportRequest{}, editor)));
}

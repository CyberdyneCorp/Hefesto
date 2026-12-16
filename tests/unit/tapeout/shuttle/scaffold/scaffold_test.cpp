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
#include <random>
#include <system_error>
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

TEST_CASE("no package path answers CORE-NOTIMPL-011 any more", "[m13-shuttle-scaffold]") {
  // Round 2 (tasks.md 6-9) implemented every scaffold stub of package/ and
  // cmd/; each now answers its own TAPEOUT-SHUTTLE code instead.
  const shuttle::ProgramProfile profile;
  hefesto::editor::EditorState editor;
  std::random_device rd;
  const auto root = std::filesystem::temp_directory_path() / ("hefesto-shuttle-scaffold-" + std::to_string(rd()));
  CHECK_FALSE(is_not_implemented(shuttle::expand_paths(profile, shuttle::Placeholders{})));
  CHECK_FALSE(is_not_implemented(shuttle::inspect_target(root / "out", profile)));
  CHECK_FALSE(is_not_implemented(shuttle::assemble_top(shuttle::AssemblyRequest{}, editor)));
  CHECK_FALSE(is_not_implemented(shuttle::write_verilog_blackbox("tt_um_x", {}, {})));
  CHECK_FALSE(is_not_implemented(shuttle::check_gl_power_pins("", "top", {})));
  CHECK_FALSE(is_not_implemented(shuttle::write_manifest(shuttle::ManifestHeader{}, {})));
  CHECK_FALSE(is_not_implemented(shuttle::write_zip(root / "out", {}, root / "missing-dir/a.zip")));
  const auto report = shuttle::validate_package(profile, root / "out");
  for (const auto& m : report.messages) {
    CHECK(m.code != kNotImplemented);
  }
  CHECK_FALSE(is_not_implemented(shuttle::export_package(shuttle::ExportRequest{}, editor)));
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
}

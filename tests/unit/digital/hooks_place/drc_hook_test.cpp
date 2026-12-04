// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook H5 of openspec/changes/m10-digital-flow design D3: supplementary
// findings merged into the DRC results (`drc why`, `drc listall why`, the
// desktop browser's why_errors) after the rule groups, and nothing changed
// without a provider or a finding. `drc find` keeps to the error plane.
// Owner: PLACE (m10-digital-flow round 1, hook H5).

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "../../drc/commands/drc_fixture.hpp"
#include "hefesto/drc/commands/reporting.hpp"

namespace drc = hefesto::drc;
namespace db = hefesto::db;
using drc::test::DrcFixture;
using drc::test::FakeRecheck;

namespace {

constexpr std::string_view kKey = "zz-h5-test";

/// Registers a provider reporting `findings` (clipped to the asked area)
/// and removes it at the end of the test.
struct ProviderGuard {
  explicit ProviderGuard(std::vector<drc::SupplementaryFinding> findings) {
    drc::set_supplementary_provider(
        std::string{kKey}, [findings](hefesto::editor::EditorState&, const db::CellDef&, const db::Rect& area) {
          std::vector<drc::SupplementaryFinding> out;
          for (const auto& f : findings) {
            if (db::overlap(f.area, area)) {
              out.push_back(f);
            }
          }
          return out;
        });
  }
  ~ProviderGuard() { drc::clear_supplementary_provider(kKey); }
  ProviderGuard(const ProviderGuard&) = delete;
  ProviderGuard& operator=(const ProviderGuard&) = delete;
};

db::CellDef* shown_top(DrcFixture& f) {
  db::CellDef* top = f.cell("top");
  f.paint(*top, db::Rect{0, 0, 40, 40});
  f.show(*top);
  f.box(*top, db::Rect{0, 0, 40, 40});
  return top;
}

const drc::SupplementaryFinding kHalo{"DIGITAL-PLACE-003", "halo of u_spm (DIGITAL-PLACE-003)", db::Rect{2, 2, 4, 4}};

}  // namespace

TEST_CASE("H5: without a provider the DRC results are unchanged",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  DrcFixture f;
  f.whys({"w"});
  db::CellDef* top = shown_top(f);
  FakeRecheck fake;
  fake.errors = {{top, db::Rect{0, 0, 1, 1}, DrcFixture::rule(6)}};
  const drc::ScopedRecheck scoped(fake.fn());
  CHECK(f.out("drc why") == "w\n");
  CHECK(f.value("drc listall why") == "w {{0 0 1 1}}");
}

TEST_CASE("H5: supplementary findings follow the rule groups as their own groups",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  DrcFixture f;
  f.whys({"w"});
  db::CellDef* top = shown_top(f);
  FakeRecheck fake;
  fake.errors = {{top, db::Rect{0, 0, 1, 1}, DrcFixture::rule(6)}};
  const drc::ScopedRecheck scoped(fake.fn());
  const ProviderGuard guard{{kHalo, {kHalo.code, kHalo.text, db::Rect{10, 10, 12, 12}}}};
  CHECK(f.out("drc why") == "w\nhalo of u_spm (DIGITAL-PLACE-003)\n");
  const auto groups = drc::why_errors(f.editor, *top, db::Rect{0, 0, 40, 40}, [] {
    drc::WhyOptions o;
    o.all = true;
    return o;
  }());
  REQUIRE(groups.size() == 2);
  CHECK(groups[1].why == 0);
  CHECK(groups[1].areas == std::vector<db::Rect>{db::Rect{2, 2, 4, 4}, db::Rect{10, 10, 12, 12}});
}

TEST_CASE("H5: a finding alone is reported where DRC finds nothing",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  DrcFixture f;
  f.whys({"w"});
  (void)shown_top(f);
  FakeRecheck fake;
  const drc::ScopedRecheck scoped(fake.fn());
  const ProviderGuard guard{{kHalo}};
  CHECK(f.out("drc why") == "halo of u_spm (DIGITAL-PLACE-003)\n");
  CHECK(f.value("drc listall why") == "{halo of u_spm (DIGITAL-PLACE-003)} {{2 2 4 4}}");
}

TEST_CASE("H5: drc find steps through error tiles only",
          "[cap:digital-flow-mixed-signal][req:Placement halo and keep-out]") {
  DrcFixture f;
  f.whys({"w"});
  db::CellDef* top = shown_top(f);
  DrcFixture::error(*top, db::Rect{20, 20, 22, 22});
  FakeRecheck fake;
  fake.errors = {{top, db::Rect{20, 20, 22, 22}, DrcFixture::rule(6)}};
  const drc::ScopedRecheck scoped(fake.fn());
  const ProviderGuard guard{{{kHalo.code, kHalo.text, db::Rect{20, 20, 22, 22}}}};
  const drc::FindResult found = drc::find_error(f.editor, *top, std::nullopt);
  REQUIRE(found.status == drc::FindStatus::found);
  REQUIRE(found.attempts.back().why.size() == 1);
  CHECK(found.attempts.back().why[0].text == "w");
}

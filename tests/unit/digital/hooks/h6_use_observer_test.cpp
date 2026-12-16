// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook H6 (openspec/changes/m10-digital-flow design D3; tasks.md 5.3): the
// instance observer list of db::rename_use, db::remove_use and the `.mag`
// read. An observer sees every rename and removal with the old and new
// identifiers after the database changed, and the read of a cell; with no
// observer of its key the edits behave as before. The digital supply-map
// observer is exercised in supply/supply_test.cpp.
//
// Owner: PLACE (core workstream, round 3).

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/use_observer.hpp"
#include "place/place_fixture.hpp"

namespace db = hefesto::db;
namespace diag = hefesto::diag;
namespace digital = hefesto::digital;
using digital::test::PlaceSession;

#define SUPPLY "[cap:digital-flow-mixed-signal][req:Supply hookup]"

namespace {

constexpr std::string_view kKey = "test.h6";

/// Records what the observer saw; removes it when the test ends.
struct Recorder {
  std::vector<std::string> seen;
  Recorder() {
    db::set_use_observer(std::string{kKey}, [this](const db::UseChange& c) -> std::optional<diag::Diagnostic> {
      static constexpr std::array<std::string_view, 3> kKinds{"renamed", "removed", "read"};
      seen.push_back(std::string{kKinds.at(static_cast<std::size_t>(c.kind))} + " " + c.parent->name() + " " +
                     std::string{c.old_id} + " " + std::string{c.new_id});
      if (c.kind == db::UseChange::Kind::read) {
        diag::Diagnostic note = diag::make("DIGITAL-PLACE-007", "read " + c.parent->name());
        note.severity = diag::Severity::info;
        return note;
      }
      return std::nullopt;
    });
  }
  Recorder(const Recorder&) = delete;
  Recorder& operator=(const Recorder&) = delete;
  ~Recorder() { db::clear_use_observer(kKey); }
};

}  // namespace

TEST_CASE("H6: renames and removals of instances reach the observers", SUPPLY) {
  PlaceSession s;
  db::CellDef* child = s.cell("leaf");
  db::PlaceOptions options;
  options.id = "x1";
  REQUIRE(db::place(*s.top, *child, options).ok());
  Recorder recorder;
  REQUIRE(db::rename_use(*db::find_use(*s.top, "x1"), "x2").ok());
  REQUIRE(db::rename_use(*db::find_use(*s.top, "x2"), "x2").ok());  // same name: no change, no call
  REQUIRE(db::remove_use(*db::find_use(*s.top, "x2")).ok());
  CHECK(recorder.seen == std::vector<std::string>{"renamed top x1 x2", "removed top x2 "});
}

TEST_CASE("H6: a .mag read reports the observers' notes", SUPPLY) {
  PlaceSession s;
  REQUIRE(s.services.view().files.create_directories("/w").ok());
  REQUIRE(s.services.view().files.write_atomic("/w/plain.mag", "magic\ntech placetest\ntimestamp 0\n<< end >>\n").ok());
  s.editor.search_paths.path = {"/w"};
  Recorder recorder;
  const auto r = s.run("load plain");
  INFO(digital::test::texts(r));
  REQUIRE(r.ok());
  CHECK(recorder.seen == std::vector<std::string>{"read plain  "});
}

TEST_CASE("H6: with the observer removed, a rename calls nothing", SUPPLY) {
  PlaceSession s;
  db::CellDef* child = s.cell("leaf");
  db::PlaceOptions options;
  options.id = "y1";
  REQUIRE(db::place(*s.top, *child, options).ok());
  std::vector<std::string> seen;
  {
    Recorder recorder;
    REQUIRE(db::rename_use(*db::find_use(*s.top, "y1"), "y2").ok());
    seen = recorder.seen;
  }
  REQUIRE(seen.size() == 1);
  REQUIRE(db::rename_use(*db::find_use(*s.top, "y2"), "y3").ok());
  CHECK(db::find_use(*s.top, "y3") != nullptr);
  CHECK(seen.size() == 1);
}

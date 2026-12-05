// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hook H1 (openspec/changes/m10-digital-flow design D3; Q-DIGITAL-12): the
// cell resolver list read_cell consults before the cell search path. A
// claiming resolver reads the cell and the search path is skipped; a
// declining resolver leaves the lookup unchanged; an empty list changes
// nothing.
//
// Owner: IMPORT (core workstream).

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "digital_fixture.hpp"
#include "hefesto/cell/mag_io.hpp"
#include "hefesto/cell/resolver.hpp"

namespace cell = hefesto::cell;
namespace diag = hefesto::diag;
using hefesto::digital::test::Scratch;
using hefesto::digital::test::Session;
using hefesto::digital::test::write_file;

#define DISCOVERY "[cap:digital-flow-block-import][req:Block discovery and loading]"

namespace {

class RecordingResolver final : public cell::CellResolver {
 public:
  explicit RecordingResolver(std::string claims) : claims_(std::move(claims)) {}

  [[nodiscard]] std::string_view id() const noexcept override { return "test.recording"; }

  std::optional<diag::Status> resolve(cell::CellIoContext& /*ctx*/, hefesto::db::CellDef& def,
                                      const cell::ReadOptions& /*options*/) override {
    asked.push_back(def.name());
    if (def.name() != claims_) {
      return std::nullopt;
    }
    def.flags().available = true;
    def.flags().no_edit = true;
    return diag::Status{diag::Done{}};
  }

  std::vector<std::string> asked;

 private:
  std::string claims_;
};

}  // namespace

TEST_CASE("a resolver is consulted before the cell search path", DISCOVERY) {
  Scratch scratch;
  // A cell file of the same name on the search path is never read.
  write_file(scratch.dir / "blk.mag", "magic\ntech minimum\ntimestamp 1\n<< end >>\n");
  Session s;
  s.editor.search_paths.path = {scratch.dir.string()};
  auto resolver = std::make_shared<RecordingResolver>("blk");
  s.editor.cell_session.resolvers.push_back(resolver);
  CHECK(cell::find_resolver(s.editor.cell_session.resolvers, "test.recording") == resolver.get());
  CHECK(cell::find_resolver(s.editor.cell_session.resolvers, "nope") == nullptr);
  const auto result = s.run("load blk");
  CHECK(result.ok());
  REQUIRE(resolver->asked == std::vector<std::string>{"blk"});
  const hefesto::db::CellDef* def = s.editor.cells.find("blk");
  REQUIRE(def != nullptr);
  CHECK(def->flags().available);
  CHECK(def->flags().no_edit);
  CHECK(def->file_path().empty());  // not read from blk.mag
}

TEST_CASE("a declining resolver leaves the search path lookup unchanged", DISCOVERY) {
  Scratch scratch;
  write_file(scratch.dir / "plain.mag", "magic\ntech minimum\ntimestamp 1\n<< end >>\n");
  for (const bool with_resolver : {false, true}) {
    Session s;
    s.editor.search_paths.path = {scratch.dir.string()};
    auto resolver = std::make_shared<RecordingResolver>("other");
    if (with_resolver) {
      s.editor.cell_session.resolvers.push_back(resolver);
    }
    const auto result = s.run("load plain");
    CHECK(result.ok());
    const hefesto::db::CellDef* def = s.editor.cells.find("plain");
    REQUIRE(def != nullptr);
    CHECK(def->flags().available);
    CHECK_FALSE(def->file_path().empty());  // read from plain.mag
    CHECK(resolver->asked == (with_resolver ? std::vector<std::string>{"plain"} : std::vector<std::string>{}));
  }
}

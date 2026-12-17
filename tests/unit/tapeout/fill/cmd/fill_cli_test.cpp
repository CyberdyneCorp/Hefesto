// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The exit statuses of hefesto-cli --fill (m13-tapeout-fill tasks.md 9.2):
// the command line cli_fill_words() builds, run through a session's
// dispatcher as the CLI runs it, mapped by cli_status() to 0, 10 or 1.
//
// Owner: COMMANDS.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "../flow_fixture.hpp"
#include "hefesto/tapeout/fill/cmd/commands.hpp"

namespace fill = hefesto::tapeout::fill;
using fill::test::FillConsole;

namespace {

int cli_fill(FillConsole& c, const fill::CliFillOptions& options) {
  std::vector<std::string> words = fill::cli_fill_words(options);
  const std::string name = words.front();
  words.erase(words.begin());
  return fill::cli_status(
      c.dispatcher->execute({name, std::move(words), hefesto::cmd::Origin::script, std::nullopt}));
}

}  // namespace

TEST_CASE("hefesto-cli --fill exits 0, 10 or 1", "[cap:tapeout-fill-and-density][req:Fill and density commands]") {
  FillConsole c;
  REQUIRE(c.fs().write_atomic("/work/chip.mag", "magic\ntech sky130T\ntimestamp 1\n<< metal1 >>\n"
                                                 "rect 1200 1200 1800 1800\n<< end >>\n")
              .ok());
  // Every window reachable: 0, and the output beside the layout.
  CHECK(cli_fill(c, fill::CliFillOptions{"/work/chip.mag", std::nullopt, false, std::nullopt, std::nullopt}) ==
        fill::kCliPass);
  CHECK(c.fs().exists("/work/chip_fill_pattern.gds.gz"));
  // No such layout, or no such recipe: 1.
  CHECK(cli_fill(c, fill::CliFillOptions{"/work/none.mag", std::nullopt, false, std::nullopt, std::nullopt}) ==
        fill::kCliError);
  CHECK(cli_fill(c, fill::CliFillOptions{"/work/chip.mag", "ghost", false, std::nullopt, std::nullopt}) ==
        fill::kCliError);
  // A window left below its minimum (TAPEOUT-FILLGEN-007): `fillgen run` answers `fail`, the CLI 10.
  CHECK(fill::cli_status(hefesto::cmd::CommandResult::success(hefesto::cmd::Value{"fail"})) ==
        fill::kCliRuleFailure);
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `iroute` command's dispatch, help and parameter subcommands
// (capability router-maze-iroute; openspec/changes/m10-plot-route tasks.md
// 11.1): the texts and formats are Magic 8.3.694's (irouter/irCommand.c,
// utils/set.c), checked against the LEG-MZ-09, -21, -22 and -23 captures.
// Each test runs the command through a dispatcher session and reads its
// report text (stdout, ROUTE-IROUTE-001) and its TxError text (stderr).
//
// Owner: IROUTE.

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "../tech/route_tech_fixture.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/route/iroute/commands.hpp"
#include "hefesto/route/iroute/session.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace route = hefesto::route;
namespace tech = hefesto::tech;
using route::test::type_named;

#define DISPATCH_REQ "[cap:router-maze-iroute][req:iroute availability and dispatch]"
#define TABLES_REQ "[cap:router-maze-iroute][req:Layer and contact parameter tables]"
#define PARAMS_REQ "[cap:router-maze-iroute][req:Search, verbosity, version and wizard parameters]"
#define SPACINGS_REQ "[cap:router-maze-iroute][req:Spacings subcommand]"
#define SAVE_REQ "[cap:router-maze-iroute][req:saveParameters file format]"
#define HELP_REQ "[cap:router-maze-iroute][req:iroute help]"
#define OFF_REQ "[cap:router-maze-iroute][req:iroute behaviour with magic-compat off]"
#define DERIVED_REQ "[cap:router-maze-iroute][req:Derived irouter style]"

namespace {

// DRC of the fixture: metal1 and metal2 width 3, metal2 spacing 4, m2c width 2.
constexpr std::string_view kIrouter =
    "style irouter\n"
    "layer m2 32 64 256 1\n"
    "layer m1 64 32 256 1\n"
    "contact m2c metal1 metal2 1024\n";

/// What one command line printed: TxPrintf text and TxError text.
struct Printed {
  std::string out;
  std::string err;
  std::vector<hefesto::cmd::CommandResult> results;

  [[nodiscard]] bool ok() const {
    for (const auto& r : results) {
      if (!r.ok()) {
        return false;
      }
    }
    return true;
  }
};

struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher;

  explicit Session(bool magic_compat = true) {
    project.compat.magic_compat = magic_compat;
    REQUIRE(hefesto::cmd::register_all_commands(registry));
    dispatcher = std::make_unique<hefesto::cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
  }

  Printed run(std::string_view line) {
    Printed p;
    p.results = hefesto::ui::run_command_line(*dispatcher, line, hefesto::cmd::Origin::script);
    for (const auto& r : p.results) {
      for (const auto& d : r.diagnostics) {
        if (d.severity == hefesto::diag::Severity::info) {
          p.out += d.text + (d.no_newline ? "" : "\n");
        } else {
          p.err += d.text + "\n";
        }
      }
    }
    return p;
  }

  void load(std::string_view body = kIrouter, std::string_view extra = {}) {
    REQUIRE(services.view().files.write_atomic("/t/route.tech", route::test::tech_text(body, extra)).ok());
    const Printed p = run("tech load /t/route.tech -noprompt");
    REQUIRE(p.ok());
  }

  [[nodiscard]] route::MazeStyle& style() {
    REQUIRE(editor.iroute.irouter.has_value());
    return *editor.iroute.irouter;
  }
};

constexpr std::string_view kLayerHeading =
    "layer          active    width   length    hCost    vCost  jogCost hintCost overCost \n"
    "-----          ------    -----   ------    -----    -----  ------- -------- -------- \n";

constexpr std::string_view kMetal2Row = "metal2            YES        3        3       32       64      256        1        1 \n";
constexpr std::string_view kMetal1Row = "metal1            YES        3        3       64       32      256        1        1 \n";

std::string read_file(const std::filesystem::path& path) {
  return route::test::read_file(path);
}

std::filesystem::path scratch(std::string_view name) {
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "hefesto_iroute_test";
  std::filesystem::create_directories(dir);
  return dir / std::string{name};
}

}  // namespace

// ---------------------------------------------------------------- dispatch

TEST_CASE("iroute without an irouter style reports the missing style", DISPATCH_REQ) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Session s(compat);
    s.load("style garouter\nlayer m2 32 64 256 1\n");
    for (const char* line : {"iroute", "iroute layers", "iroute nosuch"}) {
      const Printed p = s.run(line);
      CHECK(p.ok());
      CHECK(p.out.empty());
      CHECK(p.err == "Need irouter style in mzrouter section of technology file to use irouter.\n");
    }
  }
}

TEST_CASE("iroute subcommands match an exact name or a unique prefix without case", DISPATCH_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute VERSION").out == "\tIrouter version 1.0\n");
  CHECK(s.run("iroute vers").out == "\tIrouter version 1.0\n");
  const std::filesystem::path file = scratch("prefix.ir");
  std::filesystem::remove(file);
  const Printed p = s.run("iroute sa " + file.string());
  CHECK(p.ok());
  CHECK(p.err.empty());
  CHECK(read_file(file).starts_with("# Irouter version 1.0\n"));
}

TEST_CASE("iroute reports unknown and ambiguous subcommands", DISPATCH_REQ) {
  Session s;
  s.load();
  Printed p = s.run("iroute foo");
  CHECK(p.ok());
  CHECK(p.err ==
        "Unrecognized iroute subcommand: \"foo\"\n"
        "Valid iroute irSubcommands are:   contacts help layers route saveParameters search spacings verbosity "
        "version wizard\n");
  p = s.run("iroute s");
  CHECK(p.err == "Ambiguous iroute subcommand: \"s\"\n");
  CHECK(p.out.empty());
}

TEST_CASE("verbosity 0 silences the report text of iroute but not its errors", DISPATCH_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute verbosity").out == "\t1 (Brief messages)\n");
  CHECK(s.run("iroute verbosity 0").out.empty());
  CHECK(s.run("iroute layers").out.empty());
  const Printed bad = s.run("iroute layers nosuch");
  CHECK(bad.out.empty());
  CHECK(bad.err == "Unrecognized layer (type): \"nosuch\"\n");
  // TxPrintOff is decided when the command starts: raising the verbosity
  // prints nothing, the next command prints again (LEG-MZ-21).
  CHECK(s.run("iroute verbosity 2").out.empty());
  CHECK(s.run("iroute verbosity").out == "\t2 (Lots of statistics)\n");
}

TEST_CASE("the first iroute with the derived style prints its notice once", DERIVED_REQ) {
  Session s(false);
  s.load("", "\nlef\n    routing m1 MET1\n    routing m2 MET2\n    cut m2c VIA12\nend\n");
  REQUIRE(s.style().derived);
  CHECK(s.run("iroute version").out ==
        "Using the irouter style derived from the technology's lef section.\n\tIrouter version 1.0\n");
  CHECK(s.run("iroute version").out == "\tIrouter version 1.0\n");
}

TEST_CASE("the derived style's window is scaled to the technology's pitch", DERIVED_REQ) {
  // Q-LEGACY-147: metal1 pitch 3 + 3 is scmos's, so Magic's window first;
  // `scalegrid 1 10` makes it 60, ten times scmos's.
  Session s(false);
  s.load("", "\nlef\n    routing m1 MET1\n    routing m2 MET2\n    cut m2c VIA12\nend\n");
  REQUIRE(s.style().derived);
  CHECK(s.style().window_rate == 500);
  CHECK(s.style().window_width == 10000);
  REQUIRE(s.run("scalegrid 1 10").ok());
  CHECK(s.style().window_rate == 5000);
  CHECK(s.style().window_width == 100000);
}

TEST_CASE("a written irouter style keeps Magic's window after a rescale", DERIVED_REQ) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Session s(compat);
    s.load();
    REQUIRE(s.run("scalegrid 1 10").ok());
    CHECK(s.style().window_rate == 500);
    CHECK(s.style().window_width == 10000);
  }
}

TEST_CASE("derived window scale: smallest positive active pitch over scmos's", DERIVED_REQ) {
  route::MazeStyle style;
  const auto layer = [](tech::TileType type, int width, int spacing, bool active) {
    route::RouteLayer l;
    l.route.type = type;
    l.route.width = width;
    l.route.active = active;
    l.route.spacing.assign(8, 0);
    l.route.spacing[type] = spacing;
    return l;
  };
  CHECK(route::derived_window_scale(style) == 1);  // no layer
  style.layers.push_back(layer(1, 0, 0, true));      // pitch 0 (sky130A's metalrdl): skipped
  CHECK(route::derived_window_scale(style) == 1);
  style.layers.push_back(layer(2, 28, 28, true));  // sky130A's metal1: 56 / 6, rounded
  CHECK(route::derived_window_scale(style) == 9);
  style.layers.push_back(layer(3, 2, 2, false));  // inactive: skipped
  CHECK(route::derived_window_scale(style) == 9);
  style.layers.push_back(layer(4, 34, 34, true));  // larger: the smallest wins
  CHECK(route::derived_window_scale(style) == 9);
}

TEST_CASE("derived window scale sums a width near INT_MAX without overflow", DERIVED_REQ) {
  // A rescale saturates a width at INT_MAX (scaled_value); width + spacing
  // overflowed an int before, the wrapped pitch was skipped and the scale
  // was 1. The scale only applies to a derived style (magic-compat OFF).
  route::MazeStyle style;
  route::RouteLayer l;
  l.route.type = 1;
  l.route.width = std::numeric_limits<int>::max() - 2;
  l.route.active = true;
  l.route.spacing.assign(8, 0);
  l.route.spacing[1] = 10;
  style.layers.push_back(l);
  const std::int64_t pitch = std::int64_t{std::numeric_limits<int>::max()} + 8;
  CHECK(route::derived_window_scale(style) == (pitch + route::kScmosIrouterPitch / 2) / route::kScmosIrouterPitch);
}

// ------------------------------------------------------------------ tables

TEST_CASE("iroute layers prints Magic's table and no boolean error", TABLES_REQ) {
  Session s;
  s.load();
  Printed p = s.run("iroute layers");
  CHECK(p.out == std::string{kLayerHeading} + std::string{kMetal2Row} + std::string{kMetal1Row});
  CHECK(p.err.empty());  // Q-LEGACY-36: Magic prints `Unrecognized boolean value: "(null)"` per row
  p = s.run("iroute layers metal2");
  CHECK(p.out == std::string{kLayerHeading} + std::string{kMetal2Row});
  p = s.run("iroute layers * hCost");
  CHECK(p.out == "layer           hCost \n-----           ----- \nmetal2             32 \nmetal1             64 \n");
  p = s.run("iroute layers metal1 jog");
  CHECK(p.out == "     256 \n");
}

TEST_CASE("iroute contacts sets and shows contact parameters", TABLES_REQ) {
  Session s;
  s.load();
  Printed p = s.run("iroute contacts m2contact cost 99");
  CHECK(p.out == "      99 \n");
  CHECK(p.err.empty());
  p = s.run("iroute contacts");
  const int width = s.style().contacts.front().route.width;
  std::array<char, 128> row{};
  (void)std::snprintf(row.data(), row.size(), "m2contact         YES %8d %8d       99 \n", width, width);
  CHECK(p.out ==
        "contact        active    width   length     cost \n-------        ------    -----   ------     ---- \n" +
            std::string{row.data()});
}

TEST_CASE("iroute layers values wrap around the list and warn when uneven", TABLES_REQ) {
  // Q-LEGACY-46 (1), replicate in both modes.
  for (const bool compat : {true, false}) {
    Session s(compat);
    s.load();
    Printed p = s.run("iroute layers * hCost 10 20");
    CHECK(p.err.empty());
    CHECK(s.style().layers[0].h_cost == 10);
    CHECK(s.style().layers[1].h_cost == 20);
    p = s.run("iroute layers * hCost 1 2 3");
    CHECK(s.style().layers[0].h_cost == 1);
    CHECK(s.style().layers[1].h_cost == 2);
    CHECK(p.err == "Warning:  Number of parameter values didn't match number of parameters.\n");
    p = s.run("iroute layers * hCost 7");
    CHECK(s.style().layers[0].h_cost == 7);
    CHECK(s.style().layers[1].h_cost == 7);  // wrapped to the first value
    // NEXTVALUE ends on the last argument again: Magic does not warn.
    CHECK(p.err.empty());
  }
}

TEST_CASE("iroute layers and contacts report Magic's errors", TABLES_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute layers nosuch").err == "Unrecognized layer (type): \"nosuch\"\n");
  // Q-LEGACY-46 (3): the contact wording for a type that is not a route layer.
  CHECK(s.run("iroute layers m2contact").err == "Unrecognized route layer or contact: \"m2contact\"\n");
  CHECK(s.run("iroute layers poly hCost").err == "Unrecognized layer: \"poly\"\n");
  CHECK(s.run("iroute contacts metal1").err == "Unrecognized route-contact: \"metal1\"\n");
  CHECK(s.run("iroute layers * nosuch").err ==
        "Unrecognized parameter: nosuch\n"
        "Valid layer parameters are:   active width length hCost vCost jogCost hintCost overCost\n");
  CHECK(s.run("iroute layers metal1 nosuch").err ==
        "Unrecognized parameter: nosuch\n"
        "Valid route layer parameters are:   active width length hCost vCost jogCost hintCost overCost\n");
  CHECK(s.run("iroute contacts * c").out.starts_with("contact          cost \n"));
  CHECK(s.run("iroute layers * h").err == "Ambiguous parameter: \"h\"\n");
  Printed p = s.run("iroute layers metal1 width x");
  CHECK(p.err == "Noninteger value for integer parameter (\"x\") ignored.\n");
  CHECK(p.out == "       3 \n");
  p = s.run("iroute layers metal1 active maybe");
  CHECK(p.err == "Unrecognized boolean value: \"maybe\"\nValid values are:   yes no true false 1 0 on off\n");
  CHECK(p.out == "     YES \n");
  p = s.run("iroute layers metal1 active of");
  CHECK(p.out == "      NO \n");
  CHECK(p.err.empty());
  CHECK(s.run("iroute layers metal1 active o").err == "Ambiguous boolean value: \"o\"\n");
}

TEST_CASE("an integer that does not fit an int is refused", TABLES_REQ) {
  // Q-LEGACY-120 (proposed): Magic's atoi wraps; both modes refuse.
  for (const bool compat : {true, false}) {
    Session s(compat);
    s.load();
    const Printed p = s.run("iroute layers metal1 hCost 99999999999");
    CHECK(p.err == "Noninteger value for integer parameter (\"99999999999\") ignored.\n");
    CHECK(s.style().layers[1].h_cost == 64);
  }
}

TEST_CASE("iroute layers -list returns nested lists for the all-types form only", TABLES_REQ) {
  Session s;
  s.load();
  Printed p = s.run("iroute layers -list");
  REQUIRE(p.results.size() == 1);
  CHECK(p.out.empty());
  CHECK(p.results.front().value.to_string() == "{metal2 1 3 3 32 64 256 1 1} {metal1 1 3 3 64 32 256 1 1}");
  // Values given with -list are consumed but not applied, as Magic's Tcl build.
  p = s.run("iroute layers * * 5 -list");
  CHECK(s.style().layers[0].route.active);
  CHECK(s.style().layers[0].route.width == 3);
  // Q-LEGACY-46 (7): another form ignores -list and prints its table.
  p = s.run("iroute layers metal1 -list");
  CHECK(p.out == std::string{kLayerHeading} + std::string{kMetal1Row});
  CHECK(p.results.front().value.is_none());
}

// -------------------------------------------------- search, verbosity, wizard

TEST_CASE("iroute search shows and sets the window rate and width", PARAMS_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute search").out == "  rate=500   width=10000 \n");
  CHECK(s.run("iroute search rate 100").out == "  rate=100 \n");
  Printed p = s.run("iroute search width x");
  CHECK(p.out == "  width=10000 \n");
  CHECK(p.err == "Noninteger value for integer parameter (\"x\") ignored.\n");
  CHECK(s.run("iroute search rate -1").out == "  rate=-1 \n");
  CHECK(s.run("iroute search nosuch 1").err ==
        "Unrecognized parameter: nosuch\nValid search parameters are:   rate width\n");
  CHECK(s.run("iroute search rate 1 2").err == "Too many args on 'iroute search'\n");
  CHECK(s.run("iroute search").out == "  rate=-1   width=10000 \n");
}

TEST_CASE("iroute verbosity and version", PARAMS_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute version").out == "\tIrouter version 1.0\n");
  CHECK(s.run("iroute version x").err == "Too many args on 'iroute version'\n");
  CHECK(s.run("iroute verbosity 3").out == "\t3 (Lots of statistics)\n");
  CHECK(s.run("iroute verbosity x").err == "Bad argument: \"x\"\nArgument must be a nonnegative integer\n");
  CHECK(s.run("iroute verbosity -1").err == "Bad argument: \"-1\"\nArgument must be a nonnegative integer\n");
  CHECK(s.run("iroute verbosity 1 2").err == "'iroute verbosity' only takes one arg!\n");
  CHECK(s.style().verbosity == 3);
}

TEST_CASE("iroute wizard shows every parameter with Magic's formats", PARAMS_REQ) {
  Session s;
  s.load();
  const Printed p = s.run("iroute wizard");
  CHECK(p.out ==
        "  bloom=1 \n"
        "  bloomLimit=       0 \n"
        "  boundsIncrement=AUTOMATIC\n"
        "  estimate=     YES \n"
        "  expandEndpoints=     YES \n"
        "  penalty=1024.000000\n"
        "  penetration=AUTOMATIC\n"
        "  window=COMMAND\n");
  CHECK(p.err.empty());  // Q-LEGACY-36
}

TEST_CASE("iroute wizard sets each parameter as LEG-MZ-22 records", PARAMS_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute wizard bloom 5").out == "  bloom=5 \n");
  CHECK(s.run("iroute wizard bloomLimit 10").out == "  bloomLimit=      10 \n");
  CHECK(s.run("iroute wizard boundsIncrement 20").out == "  boundsIncrement=      20 \n");
  CHECK(s.run("iroute wizard boundsIncrement AUTOMATIC").out == "  boundsIncrement=AUTOMATIC\n");
  CHECK(s.run("iroute wizard estimate off").out == "  estimate=      NO \n");
  CHECK(s.run("iroute wizard penalty 2.0").out == "  penalty=2.000000\n");
  CHECK(s.run("iroute wizard penetration 10").out == "  penetration=      10 \n");
  CHECK(s.run("iroute wizard window 50").out == "  window=50\n");
  CHECK(s.run("iroute wizard window command").out == "  window=COMMAND\n");
  Printed p = s.run("iroute wizard window x");
  CHECK(p.out == "  window=\n");
  CHECK(p.err == "Bad argument: \"x\"\nArgument must be 'COMMAND', '.', or a nonneg. integer\n");
  p = s.run("iroute wizard boundsIncrement -3");
  CHECK(p.out == "  boundsIncrement=\n");
  CHECK(p.err == "Bad value: \"-3\"\nValue must be 'AUTOMATIC', or a nonnegative integer\n");
  CHECK(s.run("iroute wizard penalty x").err == "Bad penalty value: x\n");
  CHECK(s.run("iroute wizard nosuch 1").err ==
        "Unrecognized parameter: nosuch\nValid wizard parameters are:   bloom bloomLimit boundsIncrement "
        "estimate expandEndpoints penalty penetration window\n");
  CHECK(s.run("iroute wizard b 1").err == "Ambiguous parameter: \"b\"\n");
  CHECK(s.run("iroute wizard bloom 1 2").err == "Too many args on 'iroute wizard'\n");
}

TEST_CASE("iroute wizard penalty keeps 0.5 resolution", PARAMS_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute wizard penalty 1.3").out == "  penalty=1.000000\n");
  // Negative penalties stay legal, as Magic (Q-LEGACY-47).
  CHECK(s.run("iroute wizard penalty -2.5").out == "  penalty=-2.500000\n");
}

TEST_CASE("regression: an iroute wizard penalty out of range is rejected", PARAMS_REQ) {
  // Q-LEGACY-47, both modes: Magic converts p x 2 to int unchecked.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Session s(compat);
    s.load();
    for (const char* value : {"1e10", "-1e10", "1073741824", "inf", "nan"}) {
      INFO(value);
      const Printed p = s.run(std::string{"iroute wizard penalty "} + value);
      CHECK(p.err == std::string{"Penalty value out of range: "} + value + "\n");
      CHECK(p.out == "  penalty=1024.000000\n");
      CHECK(s.style().penalty.mantissa == 2048);
    }
    // 1073741823 reads as the float 2^30, so p x 2 is 2^31: refused.
    CHECK(s.run("iroute wizard penalty 1073741823").err == "Penalty value out of range: 1073741823\n");
    // The largest float below 2^30 fits.
    CHECK(s.run("iroute wizard penalty 1073741760").out == "  penalty=1073741760.000000\n");
  }
}

TEST_CASE("iroute wizard window . needs a layout window", PARAMS_REQ) {
  Session s;
  s.load();
  Printed p = s.run("iroute wizard window .");
  CHECK(p.out == "  window=\n");
  CHECK(p.err == "Point to a layout window first!\n");
  REQUIRE(s.editor.windows.open_frame(nullptr).ok());
  p = s.run("iroute wizard window .");
  CHECK(p.out == "  window=0\n");
  CHECK(p.err.empty());
  CHECK(s.editor.iroute.wizard_window == 0);
}

// ---------------------------------------------------------------- spacings

TEST_CASE("iroute spacings CLEAR leaves every route type without spacings", SPACINGS_REQ) {
  Session s;
  s.load();
  const Printed all = s.run("iroute spacings");
  CHECK(all.out.starts_with("metal2:  space=0 "));
  CHECK(all.out.find("metal2=4 ") != std::string::npos);
  CHECK(all.out.find("(null)") == std::string::npos);  // Q-LEGACY-35
  CHECK(s.run("iroute spacings CLEAR").out.empty());
  CHECK(s.run("iroute spacings metal1").out == "metal1:  \n\n");
  CHECK(s.run("iroute spacings").out == "metal2:  \n\nmetal1:  \n\nm2contact:  \n\n");
}

TEST_CASE("iroute spacings shows and sets single spacings", SPACINGS_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute spacings metal2 metal2").out == "\t4\n");
  CHECK(s.run("iroute spacings metal2 sub").out == "\t4\n");
  Printed p = s.run("iroute spacings metal2 metal1 7 SUBCELL nil poly 2");
  CHECK(p.out == "\t metal1=7 SUBCELL=NIL polysilicon=2\n");
  CHECK(p.err.empty());
  CHECK(s.run("iroute spacings metal2 subcell").out == "\tNIL\n");
  CHECK(s.run("iroute spacings metal2 metal1").out == "\t7\n");
  CHECK(s.run("iroute spacings metal2 metal1 -1").out == "\t metal1=NIL\n");
}

TEST_CASE("iroute spacings applies a set in part, as Magic", SPACINGS_REQ) {
  // Q-LEGACY-46 (2), replicate in both modes.
  for (const bool compat : {true, false}) {
    Session s(compat);
    s.load();
    Printed p = s.run("iroute spacings metal2 nosuch 1 metal1 bad metal3 6");
    CHECK(p.out == "\t metal3=6\n");
    CHECK(p.err ==
          "\nUnrecognized layer (type): \"nosuch\"\n"
          "Bad spacing value: bad\n"
          "Valid spacing values are:  <a nonnegative integer> -1 n nil none null\n");
    p = s.run("iroute spacings metal2 metal1 5 metal3 -2 poly 1");
    CHECK(p.out == "\t metal1=5");  // Magic returns before ending the line
    CHECK(p.err ==
          "\nBad spacing value: -2\n"
          "Valid spacing values are:  <a nonnegative integer> -1 n nil none null\n");
    CHECK(s.run("iroute spacings metal2 poly").out == "\t0\n");
    CHECK(s.run("iroute spacings metal2 metal1 1 metal3").err ==
          "Type and value args don't pair evenly.\n"
          "Usage:  *iroute spacing [routeType] [type1] [value1] [type2 value2] ... [typen valuen]\n");
    CHECK(s.run("iroute spacings poly").err == "Unrecognized route layer or contact: \"poly\"\n");
    CHECK(s.run("iroute spacings metal2 nosuch").err == "Unrecognized layer (type): \"nosuch\"\n");
  }
}

TEST_CASE("iroute spacings reads the i suffix of a saved file in internal units", SPACINGS_REQ) {
  Session s;
  s.load();
  REQUIRE(s.run("scalegrid 1 2").ok());
  CHECK(s.run("iroute spacings metal2 metal1 3i").out == "\t metal1=3\n");
  CHECK(s.run("iroute spacings metal2 metal1 3").out == "\t metal1=6\n");  // lambda
}

// ----------------------------------------------------------- saveParameters

TEST_CASE("save_parameters writes Magic's exact text", SAVE_REQ) {
  hefesto::diag::NullSink sink;
  const auto technology = route::test::load_text(route::test::tech_text(kIrouter), sink);
  const tech::TileType m2 = type_named(*technology, "metal2");
  route::IrouteSession session;
  route::MazeStyle style;
  style.name = "irouter";
  route::RouteLayer layer;
  layer.route.type = m2;
  layer.route.width = 3;
  layer.route.length = 3;
  layer.route.spacing.assign(technology->type_count(), -1);
  layer.route.spacing[m2] = 4;
  layer.route.subcell_spacing = 4;
  layer.h_cost = 32;
  layer.v_cost = 64;
  layer.jog_cost = 256;
  style.layers.push_back(layer);
  route::RouteContact contact;
  contact.route.type = type_named(*technology, "m2contact");
  contact.route.width = 4;
  contact.route.length = 4;
  contact.route.spacing.assign(technology->type_count(), -1);
  contact.route.subcell_spacing = -1;
  contact.cost = 1024;
  style.contacts.push_back(contact);
  style.types = {{route::RouteTypeRef::Kind::layer, 0}, {route::RouteTypeRef::Kind::contact, 0}};
  session.irouter = style;
  std::ostringstream out;
  REQUIRE(route::save_parameters(session, *technology, true, out).ok());
  CHECK(out.str() ==
        "# Irouter version 1.0\n"
        "#\n"
        "# This is a Magic command file generated by the Magic command\n"
        "#\t:iroute saveParameters\n"
        "# To restore these parameter settings, use the Magic `:source' command.\n"
        "\n"
        ":iroute verbosity 0\n"
        ":iroute contact m2contact *      YES        4        4     1024 \n"
        ":iroute layer metal2 *      YES        3        3       32       64      256        1        1 \n"
        ":iroute search rate 500 \n"
        ":iroute search width 10000 \n"
        ":iroute spacings CLEAR\n"
        ":iroute spacings metal2 metal2 4\n"
        ":iroute spacings metal2 SUBCELL 4\n"
        ":iroute wizard bloom 1 \n"
        ":iroute wizard bloomLimit        0 \n"
        ":iroute wizard boundsIncrement AUTOMATIC\n"
        ":iroute wizard estimate      YES \n"
        ":iroute wizard expandEndpoints      YES \n"
        ":iroute wizard penalty 1024.000000\n"
        ":iroute wizard penetration AUTOMATIC\n"
        ":iroute wizard window COMMAND\n"
        ":iroute verbosity 1\n");
}

TEST_CASE("save_parameters without an irouter style fails", SAVE_REQ) {
  hefesto::diag::NullSink sink;
  const auto technology = route::test::load_text(route::test::tech_text(""), sink);
  std::ostringstream out;
  const auto status = route::save_parameters(route::IrouteSession{}, *technology, true, out);
  REQUIRE_FALSE(status.ok());
  CHECK(status.error().code == "ROUTE-IROUTE-002");
  CHECK(out.str().empty());
}

TEST_CASE("iroute saveParameters reports its argument and file errors", SAVE_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute saveParameters").err == "Must specify save file!\n");
  CHECK(s.run("iroute saveParameters a b").err == "Too many args on ':iroute saveParameter'\n");
  const std::string missing = (scratch("no_such_dir") / "x" / "p.ir").string();
  CHECK(s.run("iroute saveParameters " + missing).err == "Could not open file '" + missing + "' for writing.\n");
}

TEST_CASE("iroute saveParameters writes the session's parameters", SAVE_REQ) {
  Session s;
  s.load();
  REQUIRE(s.run("iroute layers metal2 hCost 40").ok());
  REQUIRE(s.run("iroute wizard window 3").ok());
  const std::filesystem::path file = scratch("session.ir");
  const Printed p = s.run("iroute saveParameters " + file.string());
  CHECK(p.out.empty());
  CHECK(p.err.empty());  // Q-LEGACY-36: Magic prints one boolean error per boolean
  const std::string text = read_file(file);
  CHECK(text.find(":iroute layer metal2 *      YES        3        3       40       64      256        1        1 \n") !=
        std::string::npos);
  CHECK(text.find(":iroute spacings metal2 metal2 4\n") != std::string::npos);
  CHECK(text.find(":iroute wizard window 3\n") != std::string::npos);
  CHECK(text.find("(null)") == std::string::npos);  // Q-LEGACY-35
  CHECK(text.ends_with(":iroute verbosity 1\n"));
}

TEST_CASE("saved spacings are bare integers with magic-compat on", OFF_REQ) {
  CHECK(route::iroute::format_saved_spacing(4, true) == "4");
  Session s(true);
  s.load();
  const std::filesystem::path file = scratch("on.ir");
  REQUIRE(s.run("iroute saveParameters " + file.string()).ok());
  CHECK(read_file(file).find(":iroute spacings metal2 metal2 4\n") != std::string::npos);
}

TEST_CASE("saved spacings carry the i suffix with magic-compat off", OFF_REQ) {
  CHECK(route::iroute::format_saved_spacing(4, false) == "4i");
  Session s(false);
  s.load();
  const std::filesystem::path file = scratch("off.ir");
  REQUIRE(s.run("iroute saveParameters " + file.string()).ok());
  const std::string text = read_file(file);
  CHECK(text.find(":iroute spacings metal2 metal2 4i\n") != std::string::npos);
  CHECK(text.find(":iroute spacings metal2 SUBCELL 4i\n") != std::string::npos);
}

TEST_CASE("saved spacings read back unchanged after scalegrid with magic-compat off", OFF_REQ) {
  Session s(false);
  s.load();
  REQUIRE(s.run("scalegrid 1 2").ok());
  REQUIRE(s.run("iroute spacings metal2 metal2 8i").ok());
  const std::filesystem::path file = scratch("grid.ir");
  REQUIRE(s.run("iroute saveParameters " + file.string()).ok());
  const std::string text = read_file(file);
  REQUIRE(text.find(":iroute spacings metal2 metal2 8i\n") != std::string::npos);
  REQUIRE(s.run("iroute spacings metal2 metal2 1").ok());
  // The saved line, without its leading `:` (task 11.4 makes `source` accept it).
  REQUIRE(s.run("iroute spacings metal2 metal2 8i").ok());
  CHECK(s.run("iroute spacings metal2 metal2").out == "\t8\n");
}

// -------------------------------------------------------------------- help

TEST_CASE("iroute help lists the subcommands", HELP_REQ) {
  Session s;
  s.load();
  CHECK(s.run("iroute help").out ==
        "\niroute - route from cursor to box\n\n"
        "iroute contacts - set route-contact parameters\n"
        "iroute help - summarize iroute subcommands\n"
        "iroute layers - set route-layer parameters\n"
        "iroute route - connect point to node(s)\n"
        "iroute saveParameters - write out all irouter parameters\n"
        "\t(can be read back with :source)\n"
        "iroute search - set parameters controlling the internal search for routes\n"
        "iroute spacings - set minimum spacing between route-type and arbitrary type\n"
        "iroute verbosity - control the amount of messages printed\n"
        "iroute version - identify irouter version\n"
        "iroute wizard - set miscellaneous parameters\n"
        "\niroute help <subcmd> - print usage info for subcommand.\n\n");
}

TEST_CASE("iroute help route lists the route options", HELP_REQ) {
  Session s;
  s.load();
  const Printed p = s.run("iroute help route");
  CHECK(p.out ==
        "\niroute route - connect point to node(s)\n"
        "\nusage:\niroute route [options]\n"
        "\t-sLayers layers = layers route may start on.\n"
        "\t-sCursor = start route at cursor (DEFAULT)\n"
        "\t-sLabel name = start route at label of given name\n"
        "\t-sPoint x y = start route at given coordinates\n"
        "\t-dLayers layers = layers route may end on.\n"
        "\t-dBox = route to box (DEFAULT)\n"
        "\t-dLabel name = route to label of given name\n"
        "\t-dRect xbot ybot xtop ytop =  route to rectangle of given coordinates\n"
        "\t-dSelection = route to selection\n");
  for (const char* option : {"-sLayers", "-sCursor", "-sLabel", "-sPoint", "-dLayers", "-dBox", "-dLabel", "-dRect",
                             "-dSelection"}) {
    CHECK(p.out.find(option) != std::string::npos);
  }
  CHECK(p.out.find("-timeout") == std::string::npos);  // Q-LEGACY-46 (4)
  CHECK(s.run("iroute help s").err == "Ambiguous iroute subcommand: \"s\"\n");
}

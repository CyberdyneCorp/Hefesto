// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `sealring` command through the console (design D9; Q-TAPEOUT-39,
// -40, -41): results, each coded error raised as a Tcl error, and the
// "both modes" rules run once per magic-compat mode with identical
// outcomes. Round 1: sky130 generate; wrap, find and the IHP and gf180mcu
// generators answer CORE-NOTIMPL-011.
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/cmd/value.hpp"
#include "hefesto/ui/state.hpp"
#include "sealring_fixture.hpp"

namespace test = hefesto::tapeout::sealring::test;
namespace cmd = hefesto::cmd;

namespace {

struct Outcome {
  bool ok;
  bool raises;
  std::string code;
  std::string text;
  bool operator==(const Outcome&) const = default;
};

Outcome run(test::Console& c, std::string_view line) {
  const cmd::CommandResult r = c.run(line);
  return Outcome{r.ok(), r.raises, test::first_code(r), test::first_text(r)};
}

// The same line in a fresh session per mode: both outcomes, which must agree.
Outcome both_modes(std::string_view line, std::string_view tech = "sky130A") {
  test::Console on{tech};
  on.compat(true);
  const Outcome with = run(on, line);
  test::Console off{tech};
  off.compat(false);
  const Outcome without = run(off, line);
  INFO(line);
  CHECK(with == without);
  return with;
}

}  // namespace

TEST_CASE("Generate from a script (console)", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  test::Console c;
  const cmd::CommandResult r = c.run("sealring generate sky130A 1000 1000 -dir /out");
  INFO(test::first_code(r) << ": " << test::first_text(r));
  REQUIRE(r.ok());
  CHECK(r.value == cmd::Value{"advSeal_6um_gen"});
  CHECK(c.exists("/out/advSeal_6um_gen.gds"));
  CHECK(c.exists("/out/advSeal_6um_gen.mag"));
  CHECK(c.exists("/out/seal_ring_corner_abstract.mag"));
  // A height defaults to the width.
  REQUIRE(c.run("sealring generate sky130A 1000 -dir /square").ok());
  CHECK(c.file("/square/advSeal_6um_gen.mag") == c.file("/out/advSeal_6um_gen.mag"));
}

TEST_CASE("sealring recipes", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  test::Console c;
  const cmd::CommandResult r = c.run("sealring recipes");
  REQUIRE(r.ok());
  CHECK(r.value == cmd::Value{cmd::Value::List{cmd::Value{cmd::Value::List{"sky130A", "sky130-quadrant", "6", 0}}}});
  test::Console gf{"gf180mcuD"};
  CHECK(gf.run("sealring recipes").value ==
        cmd::Value{cmd::Value::List{cmd::Value{cmd::Value::List{"gf180mcuD", "native", "26", 0}}}});
  test::Console none{"minimum2", false};
  const cmd::CommandResult empty = none.run("sealring recipes");
  REQUIRE(empty.ok());
  CHECK(empty.value == cmd::Value{cmd::Value::List{}});
}

TEST_CASE("usage errors are TAPEOUT-SEALRING-001", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  for (const std::string_view line :
       {"sealring", "sealring bogus", "sealring recipes extra", "sealring generate", "sealring generate sky130A",
        "sealring generate sky130A 1 2 3", "sealring generate sky130A 1000 -dir", "sealring generate sky130A 1000 -bogus",
        "sealring generate sky130A 1000 -separation 5", "sealring generate sky130A 1000 -magic"}) {
    const Outcome o = both_modes(line);
    CHECK_FALSE(o.ok);
    CHECK(o.raises);
    CHECK(o.code == "TAPEOUT-SEALRING-001");
  }
  test::Console c;
  CHECK(run(c, "sealring generate sky130A 1000 -bogus").text == "sealring generate: unknown option \"-bogus\"");
  CHECK(run(c, "sealring generate sky130A 1000 -dir").text == "sealring generate: option \"-dir\" needs a value");
  CHECK(run(c, "sealring generate sky130A 1000 -magic").text ==
        "sealring generate: option \"-magic\" does not apply to recipe sky130A");
  CHECK(run(c, "sealring").text.starts_with("Usage: sealring recipes | generate <recipe>"));
  test::Console ihp{"ihp-sg13g2", false};
  CHECK(run(ihp, "sealring generate ihp-sg13g2 1000 -outer").code == "TAPEOUT-SEALRING-001");
}

TEST_CASE("an unknown recipe is TAPEOUT-SEALRING-002", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  const Outcome o = both_modes("sealring generate sky130B 1000 -dir /out");
  CHECK(o.code == "TAPEOUT-SEALRING-002");
  CHECK(o.text == "unknown seal ring recipe \"sky130B\" for technology \"sky130A\"; recipes: sky130A");
}

TEST_CASE("sky130 too small (console, both modes)", "[cap:tapeout-seal-ring][req:Seal ring input validation]") {
  const Outcome o = both_modes("sealring generate sky130A 20 -dir /out");
  CHECK(o.code == "TAPEOUT-SEALRING-003");
  CHECK(o.text == "sky130A seal ring: chip width 20 µm is too small; the minimum chip width is 38 µm");
  CHECK(both_modes("sealring generate sky130A 1e3 -dir /out").code == "TAPEOUT-SEALRING-003");
  CHECK(both_modes("sealring generate sky130A 1000.1234567 -dir /out").code == "TAPEOUT-SEALRING-003");
}

TEST_CASE("Die too large (console, both modes)", "[cap:tapeout-seal-ring][req:Seal ring input limits]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c;
    c.compat(compat);
    const Outcome o = run(c, "sealring generate sky130A 60000 1000 -dir /out");
    CHECK(o.code == "TAPEOUT-SEALRING-040");
    CHECK(o.text == "die side 60012 µm exceeds the 50 000 µm limit");
    CHECK_FALSE(c.exists("/out"));
  }
}

TEST_CASE("Option -exact keeps an off-grid size and warns (both modes)", "[cap:tapeout-seal-ring][req:Seal ring input validation]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c;
    c.compat(compat);
    const cmd::CommandResult r = c.run("sealring generate sky130A 1000.0075 1000 -exact -dir /out");
    REQUIRE(r.ok());
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].code == "TAPEOUT-SEALRING-004");
    CHECK(r.diagnostics[0].severity == hefesto::diag::Severity::warning);
    // The abstract keeps swidth = round(101200.75) = 101201 (not snapped).
    CHECK(c.file("/out/advSeal_6um_gen.mag").find("FIXED_BBOX 0 0 101201 101200") != std::string::npos);
    // Without -exact the size snaps to 1000.01 (the nearest larger 5 nm
    // size): no warning, swidth = round(101201.0).
    const cmd::CommandResult snapped = c.run("sealring generate sky130A 1000.0075 1000 -dir /snapped");
    REQUIRE(snapped.ok());
    CHECK(snapped.diagnostics.empty());
    CHECK(c.file("/snapped/advSeal_6um_gen.mag").find("FIXED_BBOX 0 0 101201 101200") != std::string::npos);
  }
}

TEST_CASE("existing outputs are TAPEOUT-SEALRING-020 (both modes)", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    test::Console c;
    c.compat(compat);
    REQUIRE(c.run("sealring generate sky130A 1000 -dir /out").ok());
    const std::string before = c.file("/out/advSeal_6um_gen.mag");
    const Outcome o = run(c, "sealring generate sky130A 2000 -dir /out");
    CHECK(o.code == "TAPEOUT-SEALRING-020");
    CHECK(o.text == "/out/advSeal_6um_gen.gds already exists; use -force to replace it");
    CHECK(c.file("/out/advSeal_6um_gen.mag") == before);
    REQUIRE(c.run("sealring generate sky130A 2000 -dir /out -force").ok());
    CHECK(c.file("/out/advSeal_6um_gen.mag") != before);
  }
}

TEST_CASE("missing templates are TAPEOUT-SEALRING-010", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  for (const bool compat : {true, false}) {
    test::Console c{"sky130A", false};
    c.compat(compat);
    const Outcome o = run(c, "sealring generate sky130A 1000 -dir /out");
    CHECK(o.code == "TAPEOUT-SEALRING-010");
    CHECK(o.text.starts_with("seal ring template missing: /pdk/sky130A/libs.tech/magic/seal_ring_generator/"));
  }
}

TEST_CASE("an interrupt during generate writes nothing", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  test::Console c;
  hefesto::ui::state(c.editor).interrupt_pending = true;  // Ctrl-C before the first step
  const cmd::CommandResult r = c.run("sealring generate sky130A 1000 -dir /out");
  CHECK_FALSE(r.ok());
  CHECK(test::first_code(r) == "UI-INTERRUPT-001");
  CHECK_FALSE(c.exists("/out/advSeal_6um_gen.gds"));
  CHECK_FALSE(c.exists("/out/advSeal_6um_gen.mag"));
  CHECK_FALSE(c.exists("/out/seal_ring_corner_abstract.mag"));
}

TEST_CASE("round-2 paths answer CORE-NOTIMPL-011", "[cap:tapeout-seal-ring][req:Seal ring command]") {
  CHECK(both_modes("sealring wrap").code == "CORE-NOTIMPL-011");
  CHECK(both_modes("sealring find").code == "CORE-NOTIMPL-011");
  CHECK(both_modes("sealring generate ihp-sg13g2 1000", "ihp-sg13g2").code == "CORE-NOTIMPL-011");
  CHECK(both_modes("sealring generate gf180mcuD 3880 5070", "gf180mcuD").code == "CORE-NOTIMPL-011");
  // Validation runs first: limits hold for every recipe already.
  CHECK(both_modes("sealring generate gf180mcuD 60000 5070", "gf180mcuD").code == "TAPEOUT-SEALRING-040");
  CHECK(both_modes("sealring generate ihp-sg13g2 1000 -separation 2000", "ihp-sg13g2").code ==
        "TAPEOUT-SEALRING-040");
}

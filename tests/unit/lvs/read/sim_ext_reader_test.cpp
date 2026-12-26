// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `.sim` and legacy `.ext` readers (capability lvs-netlist-input
// ".sim input", "Legacy .ext input"; tasks.md 6.3, M9 R6, Q-LVS-1). Written
// from the spec text only (netgen clean room, Q-LVS-30).
//
// Owner: LVSREAD.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/lvs/net/codes.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "read_fixture.hpp"

using lvs_test::connections;
using lvs_test::instance;
using lvs_test::port_names;
using lvs_test::property;
using lvs_test::Reading;
namespace lvs = hefesto::lvs;
namespace codes = hefesto::lvs::read_codes;
using Names = std::vector<std::string>;

namespace {

auto sim(Reading& r, std::string_view text, std::string name = "in.sim") {
  return r.read_as(text, std::move(name), lvs::Format::sim);
}

auto ext(Reading& r, std::string_view text, std::string name = "/w/top.ext") {
  return r.read_as(text, std::move(name), lvs::Format::ext);
}

}  // namespace

// ---------------------------------------------------------------- .sim

TEST_CASE("sim scaling", "[cap:lvs-netlist-input][req:.sim input]") {
  Reading r;
  REQUIRE(sim(r, "| units: 100 tech: scmos\nn a y gnd 2 4 10 20\n").ok());
  const auto& top = r.cell("in.sim");
  CHECK(top.flags.top);
  const auto& n = instance(top, "n@10,20");
  CHECK(property(n, "length") == "2e-06");
  CHECK(property(n, "width") == "4e-06");
  CHECK(connections(top, n) == Names{"y", "a", "gnd"});  // drain gate source
  const auto& model = r.cell("n");
  CHECK(model.device_class == lvs::DeviceClass::nmos);
  CHECK(port_names(model) == Names{"drain", "gate", "source"});
  REQUIRE(model.properties.size() == 2);
  CHECK(model.properties[0].key == "length");
  CHECK(model.properties[0].type == lvs::PropertyType::real);
  CHECK(model.properties[0].tolerance == 0.01);
}

TEST_CASE("sim record table", "[cap:lvs-netlist-input][req:.sim input]") {
  Reading r;
  REQUIRE(sim(r, "| a comment\np g d s 1 2\ne t ba bb\nb base em col\nc x y 5\nr x y 100\nz e1 e2 body 7\n").ok());
  const auto& top = r.cell("in.sim");
  REQUIRE(top.instances.size() == 6);
  CHECK(r.cell("p").device_class == lvs::DeviceClass::pmos);
  CHECK(r.cell("e").device_class == lvs::DeviceClass::ecap);
  CHECK(r.cell("b").device_class == lvs::DeviceClass::npn);
  CHECK(port_names(r.cell("b")) == Names{"collector", "base", "emitter"});
  CHECK(connections(top, instance(top, "b1")) == Names{"col", "base", "em"});
  CHECK(property(instance(top, "c1"), "value") == "5e-15");
  CHECK(property(instance(top, "r1"), "value") == "100");
  CHECK(r.cell("z").device_class == lvs::DeviceClass::res3);
  CHECK(property(instance(top, "p1"), "length") == "1e-08");  // no units line: scale 1
}

TEST_CASE("R14-LVS-5: sim records without a position are numbered per type (NG-READ-11)",
          "[cap:lvs-netlist-input][req:.sim input]") {
  for (const bool compat : {true, false}) {
    Reading r;
    r.options.netgen_compat = compat;
    REQUIRE(sim(r, "| units: 100\nn a b c 2 4 10 20\np a b d 2 8\nc b c 5\nr a c 100\ne a b c 2 4\nb a b c\n"
                   "p a c d 2 8\n")
                .ok());
    const auto& top = r.cell("in.sim");
    Names names;
    for (const auto& i : top.instances) {
      names.push_back(i.name);
    }
    CHECK(names == Names{"n@10,20", "p1", "c1", "r1", "e1", "b1", "p2"});
    // netgen-compat ON: an `e` record keeps no length and width; OFF keeps them.
    const auto& e = instance(top, "e1");
    CHECK(e.properties.front().empty() == compat);
    CHECK(property(instance(top, "p1"), "width") == "8e-06");
  }
}

TEST_CASE("sim input is case-sensitive and skips unknown records","[cap:lvs-netlist-input][req:.sim input]") {
  Reading r;
  REQUIRE(sim(r, "n a Y y 1 1\nq what is this\n").ok());
  const auto& top = r.cell("in.sim");
  CHECK(top.find_net("Y") != top.find_net("y"));
  CHECK(r.db.case_sensitive_read);
  CHECK(r.texts(codes::kRecordSkipped) == Names{"Ignoring .sim record starting with: q"});
  CHECK(r.texts(codes::kSummary) == Names{"File in.sim read with 1 warning."});
}

TEST_CASE("sim limits", "[cap:lvs-netlist-input][req:Input limits]") {
  Reading r;
  r.options.limits.devices = 1;
  const auto read = sim(r, "n a b c\nn a b c\n");
  REQUIRE_FALSE(read.ok());
  CHECK(read.error().code == lvs::net_codes::kDeviceLimit);
  Reading names;
  names.options.limits.name_length = 4;
  const auto long_name = sim(names, "n abcde b c\n");
  REQUIRE_FALSE(long_name.ok());
  CHECK(long_name.error().code == codes::kNameLength);
}

// ---------------------------------------------------------------- .ext

TEST_CASE("device records ignored", "[cap:lvs-netlist-input][req:Legacy .ext input]") {
  // Q-LVS-1: replicated in both netgen-compat modes.
  for (const bool compat : {true, false}) {
    Reading r;
    r.options.netgen_compat = compat;
    REQUIRE(ext(r, "tech scmos\nversion 7.3\nnode a 0 0 0 0 ndiff\n"
                   "device mosfet nfet 0 0 1 1 2 2 \"subs\" a 2 0 b 2 0 c 2 0\n")
                .ok());
    CHECK(r.cell("/w/top.ext").instances.empty());
  }
}

TEST_CASE("fet, cap, equiv and merge records", "[cap:lvs-netlist-input][req:Legacy .ext input]") {
  Reading r;
  REQUIRE(ext(r, "node g 0 0 0 0 poly\nfet nfet 10 20 12 22 4 8 sub g 2 0 s 2 0 d 2 0\n"
                 "fet pfet 30 20 32 22 4 8 sub g 2 0 x 2 0\nfet weird 0 0 1 1 1 1 sub g 2 0 s 2 0 d 2 0\n"
                 "cap s d 20\nequiv d dd\nmerge x s 0\n")
              .ok());
  const auto& top = r.cell("/w/top.ext");
  REQUIRE(top.instances.size() == 3);
  CHECK(connections(top, instance(top, "n@10,20")) == Names{"d", "g", "s"});
  CHECK(connections(top, instance(top, "p@30,20")) == Names{"s", "g", "s"});  // x merged into s
  CHECK(property(instance(top, "c@1"), "value") == "2e-17");
  CHECK(top.find_net("dd") == lvs::kNoNet);
}

TEST_CASE("use records flatten the child", "[cap:lvs-netlist-input][req:Legacy .ext input]") {
  Reading r;
  r.add_file("/w/inv.ext", "fet nfet 0 0 1 1 1 1 sub a 2 0 vss 2 0 y 2 0\n");
  REQUIRE(ext(r, "use inv i1 1 0 0 0 1 0\nuse inv i2 1 0 0 0 1 0\nuse gone g1 1 0 0 0 1 0\n"
                 "merge i1/y i2/a\nuse inv a[0:1:1] 1 0 0 0 1 0\n")
              .ok());
  const auto& top = r.cell("/w/top.ext");
  REQUIRE(top.instances.size() == 2);
  CHECK(connections(top, instance(top, "i1/n@0,0")) == Names{"i1/y", "i1/a", "i1/vss"});
  CHECK(connections(top, instance(top, "i2/n@0,0")) == Names{"i2/y", "i1/y", "i2/vss"});
  CHECK(r.texts(codes::kRecordSkipped) ==
        Names{"Use of unknown cell gone: no file /w/gone.ext", "Ignoring malformed .ext record starting with: use"});
}

TEST_CASE("a use cycle stops at the include depth", "[cap:lvs-netlist-input][req:Input limits]") {
  Reading r;
  r.add_file("/w/a.ext", "use b x 1 0 0 0 1 0\n");
  r.add_file("/w/b.ext", "use a y 1 0 0 0 1 0\n");
  const auto read = ext(r, "use a z 1 0 0 0 1 0\n");
  REQUIRE_FALSE(read.ok());
  CHECK(read.error().code == codes::kIncludeDepth);
  CHECK(r.db.cells.empty());  // a failed read leaves nothing
}

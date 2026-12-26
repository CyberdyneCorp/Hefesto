// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structural Verilog reader (capability lvs-netlist-input "Structural
// Verilog input"; tasks.md 6.3, M9 R6). Written from the spec text, the
// decision rows and the black-box captures only (netgen clean room,
// Q-LVS-30).
//
// Owner: LVSREAD.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/lvs/net/codes.hpp"
#include "hefesto/lvs/net/names.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "hefesto/lvs/report/format.hpp"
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

auto verilog(Reading& r, std::string_view text, std::string name = "in.v") {
  return r.read_as(text, std::move(name), lvs::Format::verilog);
}

}  // namespace

TEST_CASE("named connections", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module inv(input A, output Y);\nendmodule\n"
                     "module top(n1, n2);\n  input n1; output n2;\n  inv u1 (.Y(n2), .A(n1));\nendmodule\n")
              .ok());
  const auto& top = r.cell("top");
  CHECK(port_names(r.cell("inv")) == Names{"A", "Y"});
  CHECK(connections(top, instance(top, "u1")) == Names{"n1", "n2"});
  CHECK_FALSE(r.cell("inv").flags.placeholder);
  CHECK(r.cell("inv").flags.verilog);  // every cell the reader defines is marked
}

TEST_CASE("non-ANSI and ANSI port lists with bus ranges", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module a(d, y);\n input [3:0] d;\n output y;\nendmodule\n"
                     "module b(input wire [0:1] p, q, output logic z);\nendmodule\n")
              .ok());
  CHECK(port_names(r.cell("a")) == Names{"d[3]", "d[2]", "d[1]", "d[0]", "y"});
  CHECK(port_names(r.cell("b")) == Names{"p[0]", "p[1]", "q[0]", "q[1]", "z"});
  CHECK(r.cell("a").device_class == lvs::DeviceClass::subcircuit);
}

TEST_CASE("bit selects, part selects, concatenations and literals",
          "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module leaf(input [5:0] d, input e);\nendmodule\n"
                     "module top;\n  wire [3:0] x; wire y;\n"
                     "  leaf u1 ({x[1:0], y, {2{1'b0}}, x[3]}, x[2]);\n"
                     "  leaf u2 (.d(x[0 +: 2]), .e());\nendmodule\n")
              .ok());
  const auto& top = r.cell("top");
  CHECK(connections(top, instance(top, "u1")) == Names{"x[1]", "x[0]", "y", "1'b0", "1'b0", "x[3]", "x[2]"});
  // LSB aligned: the two bits go to d[1] and d[0]; e is left unconnected.
  CHECK(connections(top, instance(top, "u2")) == Names{"-", "-", "-", "-", "x[1]", "x[0]", "-"});
}

TEST_CASE("assign aliases nets", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module buf1(input a, output y);\nendmodule\n"
                     "module top(i, o);\n input i; output o;\n wire n, m = n;\n"
                     " assign o = m;\n assign {p, q} = {i, i};\n buf1 b (.a(q), .y(n));\nendmodule\n")
              .ok());
  const auto& top = r.cell("top");
  // n and m merge into the port net o; q (and p) merge into the port net i.
  CHECK(connections(top, instance(top, "b")) == Names{"i", "o"});
  CHECK(top.find_net("n") == lvs::kNoNet);
  CHECK(top.find_net("m") == lvs::kNoNet);
}

TEST_CASE("parameters and instance overrides", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module res #(parameter W = 2, parameter L = 1.5) (input a, b);\n localparam K = W * 2;\n"
                     " wire [K-1:0] bus;\nendmodule\n"
                     "module top;\n res #(.W(4)) r1 (x, y);\n res #(8, 3e-6) r2 (x, y);\nendmodule\n")
              .ok());
  const auto& res = r.cell("res");
  REQUIRE(res.find_property_def("W") != nullptr);
  CHECK(res.find_property_def("W")->default_value == "2");
  CHECK(res.find_property_def("L")->default_value == "1.5");
  CHECK(res.find_property_def("K") == nullptr);  // a localparam is no property
  CHECK(res.find_net("bus[3]") != lvs::kNoNet);
  const auto& top = r.cell("top");
  CHECK(property(instance(top, "r1"), "W") == "4");
  CHECK(property(instance(top, "r2"), "W") == "8");
  CHECK(property(instance(top, "r2"), "L") == "3e-6");
}

TEST_CASE("macros, conditionals and includes", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  r.add_file("/w/cells.vh", "module leaf(input a);\nendmodule\n");
  REQUIRE(verilog(r, "`timescale 1ns/1ps\n`define W 3\n`define PAIR(a, b) {a, b}\n`include \"cells.vh\"\n"
                     "`ifdef MISSING\nmodule gone; endmodule\n`else\nmodule top;\n wire [`W-1:0] v;\n"
                     " leaf u (`PAIR(v[2], v[1]));\nendmodule\n`endif\n`undef W\n",
                  "/w/in.v")
              .ok());
  CHECK_FALSE(r.has_cell("gone"));
  const auto& top = r.cell("top");
  CHECK(top.find_net("v[2]") != lvs::kNoNet);
  CHECK(connections(top, instance(top, "u")) == Names{"v[1]"});  // LSB aligned
}

TEST_CASE("generate loops with integer bounds", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module inv(input a, output y); endmodule\n"
                     "module top(input [2:0] a, output [2:0] y);\n genvar i;\n"
                     " generate for (i = 0; i < 3; i = i + 1) begin : g\n   wire t;\n"
                     "   inv u (.a(a[i]), .y(t));\n   assign y[i] = t;\n end endgenerate\n"
                     " for (genvar k = 2; k > 0; k--) inv w (.a(a[k]), .y());\n"
                     " if (3 > 2) begin inv c1 (a[0], ); end else begin inv c2 (a[0], ); end\nendmodule\n")
              .ok());
  const auto& top = r.cell("top");
  CHECK(connections(top, instance(top, "g[0].u")) == Names{"a[0]", "y[0]"});
  CHECK(connections(top, instance(top, "g[2].u")) == Names{"a[2]", "y[2]"});
  CHECK(connections(top, instance(top, "genblk2[2].w")) == Names{"a[2]", "-"});
  CHECK(connections(top, instance(top, "genblk2[1].w")) == Names{"a[1]", "-"});
  CHECK(top.instances.size() == 6);
  CHECK(connections(top, instance(top, "c1")) == Names{"a[0]", "-"});
}

TEST_CASE("procedural code and primitives are skipped", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "primitive udp(o, i); output o; input i; table 0:1; endtable endprimitive\n"
                     "module top(input clk, d, output q);\n reg r;\n"
                     " always @(posedge clk) begin if (d) r <= 1; else begin r <= 0; end end\n"
                     " initial r = 0;\n specify (d => q) = 1; endspecify\n"
                     " function f; input x; f = x; endfunction\n assign q = d;\nendmodule\n")
              .ok());
  const auto& top = r.cell("top");
  CHECK(top.instances.empty());
  CHECK_FALSE(r.has_cell("udp"));
  CHECK(r.texts(codes::kVerilogSkipped).empty());
}

TEST_CASE("an unsupported statement is skipped with a warning", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module leaf(input a); endmodule\nmodule top;\n assign x = ~y;\n leaf i1 (.nope(z));\n"
                     " leaf i2 (z);\nendmodule\n")
              .ok());
  const auto warnings = r.texts(codes::kVerilogSkipped);
  REQUIRE(warnings.size() == 2);
  CHECK(warnings[1] == "Verilog: module leaf has no port nope (instance i1)");
  CHECK(r.cell("top").instances.size() == 2);
  CHECK(r.texts(codes::kSummary) == Names{"File in.v read with 2 warnings."});
}

TEST_CASE("a module instanced before its definition", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  r.options.netgen_compat = false;
  REQUIRE(verilog(r, "module top; leaf u (.q(b), .p(a)); later l (x, y); endmodule\n"
                     "module leaf(input p, output q); endmodule\n")
              .ok());
  const auto& top = r.cell("top");
  CHECK(connections(top, instance(top, "u")) == Names{"a", "b"});
  CHECK_FALSE(r.cell("leaf").flags.placeholder);
  // a class no read defines is a placeholder marked as read from Verilog
  const auto& later = r.cell("later");
  CHECK(later.flags.placeholder);
  CHECK(later.flags.verilog);
  CHECK(later.device_class == lvs::DeviceClass::module);
  CHECK(port_names(later) == Names{"1", "2"});
  CHECK(r.texts(codes::kUndefinedCell) == Names{"Call to undefined subcircuit later", "Creating placeholder cell definition."});
}

TEST_CASE("R14-LVS-7: a Verilog placeholder is one uncounted line, netgen-compat ON (NG-READ-09)",
          "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module top; later l (x, y); endmodule\n").ok());
  CHECK(r.texts(codes::kUndefinedCell) == Names{"Creating placeholder cell definition for module later."});
  CHECK(r.texts(codes::kSummary).empty());
}

TEST_CASE("Verilog placeholder redefined in SPICE", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module top(a, b); input a, b; leaf u1 (.q(b), .p(a)); endmodule\n").ok());
  r.options.file_number = 0;
  REQUIRE(r.read(".subckt leaf p q\nR1 p q 1k\n.ends\n", "leaf.spice").ok());
  // R14-LVS-7, netgen-compat ON (NG-READ-09): the pin table of the
  // placeholder against the definition follows the line.
  const std::string divider(43, '-');
  CHECK(r.texts(codes::kVerilogPlaceholder) ==
        Names{"Verilog placeholder leaf replaced by SPICE definition\n\nSubcircuit pins:\n" +
              lvs::column_row("Circuit 1: _PLACEHOLDER_", "Circuit 2: leaf", {}) + divider + "|" + divider + "\n" +
              lvs::column_row("q", "q", {}) + lvs::column_row("p", "p", {}) + std::string(87, '-')});
  const auto& top = r.cell("top");
  CHECK(connections(top, instance(top, "u1")) == Names{"a", "b"});
  CHECK_FALSE(r.cell("leaf").flags.placeholder);
}

TEST_CASE("R14-LVS-7: no placeholder pin table with netgen-compat OFF",
          "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  r.options.netgen_compat = false;
  REQUIRE(verilog(r, "module top(a, b); input a, b; leaf u1 (.q(b), .p(a)); endmodule\n").ok());
  r.options.file_number = 0;
  REQUIRE(r.read(".subckt leaf p q\nR1 p q 1k\n.ends\n", "leaf.spice").ok());
  CHECK(r.texts(codes::kVerilogPlaceholder) == Names{"Verilog placeholder leaf replaced by SPICE definition"});
}

TEST_CASE("escaped identifiers keep the backslash and the trailing space",
          "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module top (Vdd, \\a[1] );\n input Vdd;\n input \\a[1] ;\nendmodule\n").ok());
  CHECK(port_names(r.cell("top")) == Names{"Vdd", "\\a[1] "});
  // matching rule: equal to the unescaped name only case-insensitively
  CHECK(lvs::names_equal("\\a[1] ", "a[1]", true));
  CHECK_FALSE(lvs::names_equal("\\a[1] ", "a[1]", false));
  CHECK_FALSE(r.cell("top").flags.case_insensitive);
}

TEST_CASE("Verilog after a SPICE read, netgen-compat ON (R6-10)",
          "[cap:lvs-netlist-input][req:Name matching and case sensitivity]") {
  Reading r;
  REQUIRE(r.read("R1 a b 1k\n", "x.spice").ok());
  REQUIRE(verilog(r, "module xv(a, b); input a; output b; endmodule\n", "x.v").ok());
  CHECK(r.printed("Warning:  A case-insensitive file has been read and so the\tverilog file must be treated "
                  "case-insensitive to match."));
  CHECK(r.cell("xv", 1).flags.case_insensitive);
  CHECK_FALSE(r.db.case_sensitive_read);
}

TEST_CASE("Verilog after a SPICE read, netgen-compat OFF (R6-10)",
          "[cap:lvs-netlist-input][req:Name matching and case sensitivity]") {
  Reading r;
  r.options.netgen_compat = false;
  REQUIRE(r.read("R1 a b 1k\n", "x.spice").ok());
  REQUIRE(verilog(r, "module xv(a, b); input a; output b; endmodule\n", "x.v").ok());
  CHECK(r.texts(codes::kCaseSensitive).empty());
  CHECK_FALSE(r.cell("xv", 1).flags.case_insensitive);
  CHECK(r.db.case_sensitive_read);
}

TEST_CASE("a Verilog read alone is case-sensitive", "[cap:lvs-netlist-input][req:Name matching and case sensitivity]") {
  for (const bool compat : {true, false}) {
    Reading r;
    r.options.netgen_compat = compat;
    REQUIRE(verilog(r, "module top(Vdd, VDD); input Vdd, VDD; endmodule\n").ok());
    CHECK(port_names(r.cell("top")) == Names{"Vdd", "VDD"});
    CHECK(r.cell("top").ports[0].net != r.cell("top").ports[1].net);
    CHECK(r.db.case_sensitive_read);
  }
}

TEST_CASE("duplicate modules and self instances", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  REQUIRE(verilog(r, "module m(a); input a; endmodule\nmodule m(a, b); input a, b; m x (a); endmodule\n").ok());
  CHECK(r.printed("Duplicate cell m in file"));
  CHECK(r.printed("Renaming original cell to m[[0]]"));
  CHECK(r.cell("m").instances.empty());  // instanced inside itself: skipped
  CHECK(r.texts(codes::kVerilogSkipped) == Names{"Verilog: module m is instanced inside of itself; instance x skipped"});
}

TEST_CASE("ignored classes apply to Verilog instances", "[cap:lvs-netlist-input][req:Structural Verilog input]") {
  Reading r;
  r.options.ignore = {{"fill", lvs::IgnoredClass::Kind::class_}, {"cap", lvs::IgnoredClass::Kind::shorted}};
  REQUIRE(verilog(r, "module top; fill f1 (a); cap c1 (a, a); cap c2 (a, b); endmodule\n").ok());
  CHECK(r.cell("top").instances.size() == 1);
  CHECK(r.texts(codes::kIgnoredCall) ==
        Names{"Class 'fill' instanced in input but is being ignored.", "Instance of 'cap' is shorted, ignoring."});
}

TEST_CASE("automatic black boxes apply to empty modules", "[cap:lvs-netlist-input][req:Library and black-box reads]") {
  Reading r;
  r.options.auto_blackbox = true;
  REQUIRE(verilog(r, "module ip(input a); endmodule\nmodule top; ip u (x); endmodule\n").ok());
  CHECK(r.cell("ip").device_class == lvs::DeviceClass::module);
  CHECK(r.cell("top").device_class == lvs::DeviceClass::subcircuit);
}

// ---------------------------------------------------------------- limits

TEST_CASE("Generate-loop tokens are limited per read in both modes",
          "[cap:lvs-netlist-input][req:Input limits]") {
  // Fuzz timeouts of round 6: `!i < 3` is always true, so a loop whose body
  // elaborates nothing ran millions of iterations. R6-9 (fix pass): an
  // iteration is charged the tokens it visits (condition, step and body)
  // beyond 64 per bit or instance it elaborated.
  for (const bool compat : {true, false}) {
    Reading r;
    r.options.netgen_compat = compat;
    r.options.limits.generate_tokens = 70;
    const auto ok = verilog(r, "module t; for (genvar i = 0; i < 40; i = i + 1) m u (x); endmodule\n");
    CHECK(ok.ok());
    CHECK(r.cell("t").instances.size() == 40);
    Reading again;
    again.options.netgen_compat = compat;
    again.options.limits.generate_tokens = 70;
    const auto read = verilog(again, "module t; for (genvar i = 0; !i < 3; i = i + 1) begin end endmodule\n");
    REQUIRE_FALSE(read.ok());
    CHECK(read.error().code == codes::kVerilogLimit);
    CHECK(read.error().text.find("generate-loop tokens") != std::string::npos);
  }
  lvs::ReadLimits limits;
  limits.generate_tokens = (std::uint64_t{1} << 21) + 1;
  CHECK_FALSE(lvs::validate_limits(limits).ok());
}

TEST_CASE("A productive generate loop is not charged generate-loop tokens in both modes",
          "[cap:lvs-netlist-input][req:Input limits]") {
  // Regression (R6-9, fix pass): charging every iteration's whole span made
  // a productive loop (about 40 tokens per iteration) fail the token limit
  // far below the iteration and elaborated-bit limits. Each iteration here
  // elaborates four items (the instance and three bits), which pay for its
  // tokens, so a token limit of 1024 is not reached. LVS-F1 bounds the
  // tokens taken inside generate loops (65536 by default), so the loop runs
  // 1024 iterations (about 41000 tokens), not 65536 as before LVS-F1.
  const std::string text =
      "module t(x, y, z); input [1023:0] x, y, z;\n"
      "for (genvar i = 0; i < 1024; i = i + 1) cell u (.a(x[i]), .b(y[i]), .c(z[i]));\nendmodule\n";
  for (const bool compat : {true, false}) {
    Reading r;
    r.options.netgen_compat = compat;
    r.options.limits.generate_tokens = 1024;
    const auto read = verilog(r, text);
    REQUIRE(read.ok());
    CHECK(r.cell("t").instances.size() == 1024);
  }
}

TEST_CASE("A generate body that visits many tokens per elaborated item is charged",
          "[cap:lvs-netlist-input][req:Input limits]") {
  // R6-9 (fix pass): each elaborated item (the instance, its connection
  // bit) pays for 64 tokens of its iteration; the skipped branch of 320
  // tokens beside it is charged.
  std::string skipped;
  for (int k = 0; k < 64; ++k) {
    skipped += "m a (x); ";  // 5 tokens each
  }
  const std::string text = "module t; for (genvar i = 0; i < 1000; i = i + 1) begin m u (x); if (0) begin " +
                           skipped + "end end endmodule\n";
  for (const bool compat : {true, false}) {
    Reading r;
    r.options.netgen_compat = compat;
    r.options.limits.generate_tokens = 1000;
    const auto read = verilog(r, text);
    REQUIRE_FALSE(read.ok());
    CHECK(read.error().text.find("generate-loop tokens") != std::string::npos);
  }
}

TEST_CASE("R8-14: the iteration limit stops a read in both modes", "[cap:lvs-netlist-input][req:Input limits]") {
  // Fuzz finding of round 8 (timeout_elaborated_bits.v): with the former
  // default of 16777216 iterations a 354-byte loop elaborating two
  // instances per iteration ran for minutes; the default is now 65536.
  // Since LVS-F1 the default limit of tokens taken inside generate loops
  // (65536) stops a loop of tiny iterations first, so the iteration limit
  // is exercised lowered here.
  for (const bool compat : {true, false}) {
    Reading r;
    r.options.netgen_compat = compat;
    r.options.limits.generate_iterations = 100;
    const auto read = verilog(r, "module t; for (genvar i = 0; i < 101; i = i + 1) cell u (.a(x)); endmodule\n");
    REQUIRE_FALSE(read.ok());
    CHECK(read.error().code == codes::kVerilogLimit);
    CHECK(read.error().text.find("100 generate-loop iterations") != std::string::npos);
  }
}

TEST_CASE("LVS-F1: tokens taken inside generate loops are limited per read in both modes",
          "[cap:lvs-netlist-input][req:Input limits]") {
  // Fuzz timeout on PR #199 (regression-generate-for-always-true.raw):
  // `!i < 3` is always true, and each iteration elaborated two instances,
  // so the loop ran to the 65536-iteration limit (15 s in an ASan build).
  // Every token taken inside a generate loop now counts once against
  // 65536 per read, with no credit for what it elaborates, so an endless
  // loop, a huge trip count, nested loops and a generate `if` inside a
  // loop all stop early.
  const std::vector<std::string> inputs{
      "module top(input [2:0] a, output [2:0] y); genvar i;\n"
      " generate for (i = 0; !i < 3; i = i + 1) begin : Y\n"
      "  res #(.W(4)) r1 (x, y);\n  res #(8, 3e-6) r2 (x, y);\n end endgenerate\nendmodule\n",
      "module t; genvar i, j; for (i = 0; i < 1000000; i = i + 1) begin\n"
      " for (j = 0; j < 1000000; j = j + 1) begin m u (x); end end endmodule\n",
      "module t; for (genvar i = 0; !i < 3; i = i + 1) for (genvar j = 0; !j < 3; j = j + 1) m u (x); endmodule\n",
      "module t; for (genvar i = 0; i < 2147483647; i = i + 1) m u (.a(x), .b(y), .c(z)); endmodule\n",
      "module t; for (genvar i = 0; !i < 3; i = i + 1) begin if (1) begin m u (x); end else begin m v (y); end "
      "end endmodule\n",
  };
  for (const bool compat : {true, false}) {
    for (const auto& text : inputs) {
      Reading r;
      r.options.netgen_compat = compat;
      const auto read = verilog(r, text);
      REQUIRE_FALSE(read.ok());
      CHECK(read.error().code == codes::kVerilogLimit);
      CHECK(read.error().text.find("65536 tokens read inside generate loops") != std::string::npos);
    }
  }
  Reading small;
  small.options.limits.generate_work = 200;
  CHECK(verilog(small, "module t; for (genvar i = 0; i < 10; i = i + 1) m u (x); endmodule\n").ok());
  Reading nested;
  nested.options.limits.generate_work = 200;
  const auto read =
      verilog(nested, "module t; for (genvar i = 0; i < 10; i = i + 1) for (genvar j = 0; j < 10; j = j + 1) "
                      "m u (x); endmodule\n");
  REQUIRE_FALSE(read.ok());
  CHECK(read.error().text.find("200 tokens read inside generate loops") != std::string::npos);
  lvs::ReadLimits limits;
  limits.generate_work = std::uint64_t{1} << 17;
  CHECK(lvs::validate_limits(limits).ok());
  limits.generate_work = (std::uint64_t{1} << 17) + 1;
  CHECK_FALSE(lvs::validate_limits(limits).ok());
}

TEST_CASE("A generate loop that does not advance stops at once in both modes",
          "[cap:lvs-netlist-input][req:Input limits]") {
  // Fuzz timeout of round 6: `i = i` ran to the default limit of 16777216
  // iterations; the read now fails on the first repeated value.
  for (const bool compat : {true, false}) {
    Reading r;
    r.options.netgen_compat = compat;
    const auto read = verilog(r, "module t; for (genvar i = 0; i < 3; i = i) m u (x); endmodule\n");
    REQUIRE_FALSE(read.ok());
    CHECK(read.error().code == codes::kVerilogLimit);
    CHECK(read.error().text.find("does not advance") != std::string::npos);
  }
}

TEST_CASE("Verilog limits stop the read in both modes", "[cap:lvs-netlist-input][req:Input limits]") {
  for (const bool compat : {true, false}) {
    {
      Reading r;
      r.options.netgen_compat = compat;
      r.options.limits.bus_width = 16;
      r.options.limits.generate_iterations = 10;
      r.options.limits.nesting = 8;
      r.options.limits.elaborated_bits = 64;
      const auto code = [&](std::string_view text) {
        Reading fresh;
        fresh.options = r.options;
        fresh.options.sink = &fresh.sink;
        fresh.options.files = &fresh.files;
        const auto read = verilog(fresh, text);
        return read.ok() ? std::string{"ok"} : read.error().code;
      };
      CHECK(code("module t; wire [15:0] a; endmodule\n") == "ok");
      CHECK(code("module t; wire [16:0] a; endmodule\n") == codes::kVerilogLimit);
      CHECK(code("module t; m u ({17{x}}); endmodule\n") == codes::kVerilogLimit);
      CHECK(code("module t; m u (20'b0); endmodule\n") == codes::kVerilogLimit);
      CHECK(code("module t; wire [15:0] a, b, c, d, e; endmodule\n") == codes::kVerilogLimit);
      CHECK(code("module t; for (genvar i = 0; i < 10; i++) m u (x); endmodule\n") == "ok");
      CHECK(code("module t; for (genvar i = 0; i < 11; i++) m u (x); endmodule\n") == codes::kVerilogLimit);
      CHECK(code("module t; for (genvar i = 0; 1; i = i) m u (x); endmodule\n") == codes::kVerilogLimit);
      CHECK(code("module t; wire [((((((((1))))))))):0] a; endmodule\n") == codes::kVerilogLimit);
      CHECK(code("`define A `A\nmodule t; `A endmodule\n") == codes::kVerilogLimit);
    }
  }
}

TEST_CASE("Verilog devices count against the database limit", "[cap:lvs-netlist-input][req:Input limits]") {
  Reading r;
  r.options.limits.devices = 3;
  REQUIRE(verilog(r, "module t; m a (x); m b (x); m c (x); endmodule\n", "a.v").ok());
  const auto read = verilog(r, "module u; m d (x); endmodule\n", "b.v");
  REQUIRE_FALSE(read.ok());
  CHECK(read.error().code == hefesto::lvs::net_codes::kDeviceLimit);
}

TEST_CASE("hostile Verilog ends without crash or hang", "[cap:lvs-netlist-input][req:Input limits]") {
  const std::vector<std::string> inputs{
      "",
      "module",
      "module (",
      "module t(",
      "module t(input [",
      "module t; wire [3:",
      "module t; m u (.a(",
      "module t; m u ({{{{",
      "module t; for (i = 0; i < 3; i = i + 1) begin",
      "module t; if (",
      "module t; always begin begin begin",
      "module t; wire [-9223372036854775807-1:9223372036854775807] a; endmodule",
      "module t; parameter P = 1 / 0; wire [P:0] a; endmodule",
      "module t; wire [2**63:0] a; endmodule",
      "module t; m u (a[9223372036854775807 +: 9223372036854775807]); endmodule",
      "`define F(x) x x\nmodule t; `F(`F(`F(a))) endmodule",
      "`include \"in.v\"\n",
      "`ifdef X\n",
      "endmodule end end",
      "module t; end endmodule",
      std::string(5000, '{'),
      std::string("module t; m u (") + std::string(3000, '(') + ");",
  };
  for (const auto& input : inputs) {
    Reading r;
    r.add_file("in.v", input);
    (void)verilog(r, input, "in.v");
    (void)r.read_as({}, "in.v2", lvs::Format::verilog);
  }
  SUCCEED();
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The terminal area/perimeter attributes of a device in a cell used twice
// (spcnAP, ext2spice.c:3736-3760). Magic's flat visits of every instance
// share the definition's Dev, and spcnAP cuts dterm_attrs at the pair it
// read, so only the first instance writes the attribute values; the next
// ones take the node's area/perimeter once per node and class. With
// magic-compat ON Hefesto does the same; with it OFF every instance writes
// its own terminal values. Regression (NETLIST-PDK-sky130_fd_sc_hd, task
// 17.4): macro_sparecell's second nor2_2 instance read `ad=0.26` where
// Magic writes the merged VPWR's `ad=3.16`.

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "spice_fixture.hpp"

using namespace spice_test;

namespace {

constexpr const char* kHeader =
    "timestamp 0\nversion 8.3\ntech nltest\nstyle nltest\nscale 1000 1 0.5\nresistclasses 1000 5000 100\n";

constexpr const char* kChild =
    "port \"A\" 1 0 0 1 1 ndiff\n"
    "port \"B\" 2 300 0 301 1 ndiff\n"
    "port \"G\" 3 100 0 101 1 poly\n"
    "node \"A\" 0 0 0 0 ndiff 9404 432 0 0 0 0\n"
    "node \"B\" 0 0 300 0 ndiff 6298 235 0 0 0 0\n"
    "node \"G\" 0 0 100 0 poly 0 0 0 0 0 0\n"
    "device mosfet nfet 253 140 279 288 3848 400 \"A\" \"G\" 52 0 \"A\" 148 400,50 \"B\" 148 200,30\n";

constexpr const char* kTop =
    "use child c0 1 0 0 0 1 0\n"
    "use child c1 1 0 1000 0 1 0\n";

struct SharedCase : Session {
  explicit SharedCase(bool magic_compat) {
    write("nltest.tech", golden("NL-FLAT-06/input/nltest.tech"));
    write("child.ext", std::string{kHeader} + kChild);
    write("top.ext", std::string{kHeader} + kTop);
    REQUIRE(hefesto::settings::set(project, "magic-compat", magic_compat ? "on" : "off").ok());
    REQUIRE(run("scalegrid 1 2").ok());
    REQUIRE(run("tech load /w/nltest -noprompt").ok());
    REQUIRE(run("ext2spice scale off").ok());
  }

  void write(const std::string& name, const std::string& text) {
    REQUIRE(services.files().write_atomic(hefesto::platform::Path{"/w/" + name}, text).ok());
  }

  std::string netlist() {
    const auto r = run("ext2spice -p /w top");
    INFO(take_printed());
    REQUIRE(r.ok());
    auto text = services.files().read(hefesto::platform::Path{"top.spice"});
    REQUIRE(text.ok());
    return text.value();
  }
};

std::size_t count(const std::string& text, const std::string& part) {
  std::size_t n = 0;
  for (auto at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) {
    ++n;
  }
  return n;
}

}  // namespace

TEST_CASE("Only the first instance of a cell writes its terminal attribute area and perimeter with magic-compat ON",
          "[cap:netlist-spice-devices][req:Terminal area and perimeter]") {
  SharedCase c{true};
  const std::string text = c.netlist();
  INFO(text);
  CHECK(count(text, "as=0.01p ps=0.25u") == 1);
  CHECK(count(text, "ad=0.005p pd=0.15u") == 1);
  // The second instance: its nodes' values, each node and class once.
  CHECK(count(text, "as=0.2351p ps=2.16u") == 1);
  CHECK(count(text, "ad=0.15745p pd=1.175u") == 1);
}

TEST_CASE("Every instance of a cell writes its terminal attribute area and perimeter with magic-compat OFF",
          "[cap:netlist-spice-devices][req:Terminal area and perimeter]") {
  SharedCase c{false};
  const std::string text = c.netlist();
  INFO(text);
  CHECK(count(text, "as=0.01p ps=0.25u") == 2);
  CHECK(count(text, "ad=0.005p pd=0.15u") == 2);
  CHECK(count(text, "0.2351p") == 0);
}

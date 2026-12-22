// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 security review (openspec/changes/m9-lvs-simulation task 18.1, design
// D22 "Raw import"): hostile raw files against `sim::parse_raw`
// (simulation-analyses-and-results "Raw file import"). Claimed sizes that
// the file does not hold, negative or overflowing counts, many empty plots
// and malformed numbers must give a SIM-RESULT diagnostic before anything
// large is allocated, never a crash, a hang or a read past the input.
//
// Owner: SECURITY (M9 R10, BETA-EXIT workstream).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>

#include "hefesto/sim/result/raw.hpp"

namespace {

namespace sim = hefesto::sim;

std::string header(const std::string& variables, const std::string& points, const std::string& flags = "real") {
  return "Title: t\nPlotname: p\nFlags: " + flags + "\nNo. Variables: " + variables + "\nNo. Points: " + points +
         "\nVariables:\n";
}

bool refused(const std::string& text) {
  const auto plots = sim::parse_raw(text, "hostile.raw");
  return !plots.ok() && plots.error().code.rfind("SIM-RESULT-", 0) == 0;
}

}  // namespace

TEST_CASE("Hostile raw file: negative and overflowing counts are refused",
          "[cap:simulation-analyses-and-results][req:Raw file import]") {
  for (const std::string count : {"-1", "18446744073709551616", "99999999999999999999999"}) {
    INFO(count);
    CHECK(refused(header(count, "1") + "\t0\ttime\ttime\nValues:\n0\t1\n"));
    CHECK(refused(header("1", count) + "\t0\ttime\ttime\nValues:\n0\t1\n"));
  }
}

// Review finding (no fix needed): the reader takes the leading number of a count field ("0x10" as 0,
// "1e3" as 1, "1 2" as 1), as a numeric prefix parse does; whatever it reads, the file must then be
// consistent with it or be refused, never read past its end.
TEST_CASE("Hostile raw file: lenient count fields end in a consistent result or a refusal",
          "[cap:simulation-analyses-and-results][req:Raw file import]") {
  for (const std::string count : {"0x10", "1e3", "", "1 2", "+1", " 1"}) {
    INFO(count);
    for (const std::string& text : {header(count, "1") + "\t0\ttime\ttime\nValues:\n0\t1\n",
                                    header("1", count) + "\t0\ttime\ttime\nValues:\n0\t1\n"}) {
      const auto plots = sim::parse_raw(text, "lenient.raw");
      if (plots.ok()) {
        for (const sim::Plot& plot : plots.value()) {
          for (const sim::Vector& v : plot.vectors) {
            CHECK(v.real.size() <= 1);
          }
        }
      } else {
        CHECK(plots.error().code.rfind("SIM-RESULT-", 0) == 0);
      }
    }
  }
}

TEST_CASE("Hostile raw file: a claimed size the file does not hold is refused before allocating",
          "[cap:simulation-analyses-and-results][req:Raw file import]") {
  // 2^32 points of one variable claimed, a few bytes given.
  CHECK(refused(header("1", "4294967296") + "\t0\ttime\ttime\nBinary:\n" + std::string(16, '\0')));
  // Fewer variable lines than claimed.
  CHECK(refused(header("3", "1") + "\t0\ttime\ttime\nValues:\n0\t1\n"));
  // A complex plot whose binary data stops in the middle of a value.
  CHECK(refused(header("1", "2", "complex") + "\t0\tfrequency\tfrequency\nBinary:\n" + std::string(20, '\0')));
  // ASCII values that stop early.
  CHECK(refused(header("2", "3") + "\t0\ttime\ttime\n\t1\tv(a)\tvoltage\nValues:\n0\t0\n\t1\n"));
}

TEST_CASE("Hostile raw file: malformed values and indexes do not read past the file",
          "[cap:simulation-analyses-and-results][req:Raw file import]") {
  for (const std::string& text : {header("1", "1") + "\t0\ttime\ttime\nValues:\n0\tnot-a-number\n",
                                  header("1", "1") + "\t7\ttime\ttime\nValues:\n0\t1\n",
                                  header("1", "1") + "\t0\ttime\ttime\nValues:\n0\t1,5\n"}) {
    const auto plots = sim::parse_raw(text, "values.raw");
    if (plots.ok()) {
      REQUIRE(plots.value().size() == 1);
      CHECK(plots.value()[0].vectors.size() == 1);
    } else {
      CHECK(plots.error().code.rfind("SIM-RESULT-", 0) == 0);
    }
  }
}

TEST_CASE("Hostile raw file: 200 000 empty plot headers end within the budget and quickly",
          "[cap:simulation-analyses-and-results][req:Raw file import]") {
  std::string text;
  const std::string empty = header("1", "0") + "\t0\ttime\ttime\nValues:\n";
  text.reserve(empty.size() * 200000);
  for (int i = 0; i < 200000; ++i) {
    text += empty;
  }
  const auto start = std::chrono::steady_clock::now();
  const auto plots = sim::parse_raw(text, "plots.raw", std::uint64_t{1} << 20);
  const auto elapsed = std::chrono::steady_clock::now() - start;
  // Each plot's vector is charged to the 1 MiB budget, so the import stops.
  REQUIRE_FALSE(plots.ok());
  CHECK(plots.error().code == "SIM-RESULT-003");
  CHECK(elapsed < std::chrono::seconds{10});
}

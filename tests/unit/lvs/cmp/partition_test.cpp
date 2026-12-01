// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// lvs-comparison-algorithm, M9 R6: the class partition of a mismatch
// (Comparison::illegal_net_classes / illegal_device_classes, R3-9), the
// netgen-compat refinement rule for neighbours in illegal classes (taken
// from the NG-PIN-02, NG-REP-04, NG-RED-03 and NG-PIN-05 captures),
// side-aware `equate classes` (Q-LVS-29) and the round-3 and round-4 spec
// scenarios that describe as-landed behaviour. Netlists are Hefesto-authored.
//
// Owner: LVSALG.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "cmp_fixture.hpp"

namespace {

using lvs_cmp_test::kInverter;
using lvs_cmp_test::logged;
using lvs_cmp_test::Pair;
namespace lvs = hefesto::lvs;

/// One class as net or instance names: (circuit 1, circuit 2), each sorted.
using Named = std::pair<std::set<std::string>, std::set<std::string>>;

std::vector<Named> net_names(const Pair& pair, const std::vector<lvs::PartitionClass>& classes) {
  std::vector<Named> out;
  const auto& one = pair.db.cells.at(pair.one);
  const auto& two = pair.db.cells.at(pair.two);
  for (const auto& cls : classes) {
    Named named;
    for (const auto id : cls.first) {
      named.first.insert(one.net(id).name);
    }
    for (const auto id : cls.second) {
      named.second.insert(two.net(id).name);
    }
    out.push_back(std::move(named));
  }
  return out;
}

std::vector<Named> device_names(const Pair& pair, const std::vector<lvs::PartitionClass>& classes) {
  std::vector<Named> out;
  const auto& one = pair.db.cells.at(pair.one);
  const auto& two = pair.db.cells.at(pair.two);
  for (const auto& cls : classes) {
    Named named;
    for (const auto id : cls.first) {
      named.first.insert(one.instances.at(id).name);
    }
    for (const auto id : cls.second) {
      named.second.insert(two.instances.at(id).name);
    }
    out.push_back(std::move(named));
  }
  return out;
}

// NG-PIN-02 after reduction: one resistor in circuit 1, two in circuit 2,
// so the resistor class is illegal from the start.
constexpr std::string_view kOneResistor = ".subckt top A Y\nR1 A Y 1k\n.ends\n";
constexpr std::string_view kTwoResistors = ".subckt top A Y EN\nR1 A Y 1k\nR2 A EN 2k\n.ends\n";

lvs::CompareOptions mode(bool netgen_compat) {
  lvs::CompareOptions options;
  options.netgen_compat = netgen_compat;
  return options;
}

}  // namespace

// ------------------------------------------------------ class partition

TEST_CASE("Mismatch classes follow netgen's partition with netgen-compat ON",
          "[cap:lvs-comparison-algorithm][req:Iterative refinement]") {
  // Regression (M9 R6, proposed row R6-15; NG-PIN-02): a pin whose neighbour is
  // in an illegal class adds nothing to a key, so the 2:2 net class reached
  // only through the illegal resistor class is not split. Without the rule
  // every net ends in one illegal class.
  Pair pair{kOneResistor, kTwoResistors};
  auto comparison = pair.comparison(mode(true));
  comparison.converge();
  const auto nets = net_names(pair, comparison.illegal_net_classes());
  REQUIRE(nets.size() == 2);
  CHECK(nets[0] == Named{{}, {"A"}});
  CHECK(nets[1] == Named{{"A", "Y"}, {"EN", "Y"}});
  const auto devices = device_names(pair, comparison.illegal_device_classes());
  REQUIRE(devices.size() == 1);
  CHECK(devices[0] == Named{{"r:1"}, {"r:1", "r:2"}});
}

TEST_CASE("Mismatch classes are the coarsest equitable partition with netgen-compat OFF",
          "[cap:lvs-comparison-algorithm][req:Iterative refinement]") {
  // OFF refines through illegal classes as the spec states: the nets split
  // by their neighbours and every illegal piece is combined.
  Pair pair{kOneResistor, kTwoResistors};
  auto comparison = pair.comparison(mode(false));
  comparison.converge();
  const auto nets = net_names(pair, comparison.illegal_net_classes());
  REQUIRE(nets.size() == 1);
  CHECK(nets[0] == Named{{"A", "Y"}, {"A", "EN", "Y"}});
  CHECK(comparison.illegal_device_classes().size() == 1);
}

TEST_CASE("Refinement continues through legal devices after an illegal net class",
          "[cap:lvs-comparison-algorithm][req:Iterative refinement]") {
  // NG-PIN-05: the subcell instance is a legal pair, so the fanout-1 nets
  // split by pin; `y` is matched and not listed, `a`/`b` join the illegal
  // class of circuit 1's `a`. Same in both modes.
  const std::string sub = ".subckt sub A B Y\nR1 A Y 1k\nR2 B Y 1k\n.ends\n";
  for (const bool compat : {true, false}) {
    Pair pair{sub + ".subckt top a y\nX1 a a y sub\n.ends\n", sub + ".subckt top a b y\nX1 a b y sub\n.ends\n"};
    auto comparison = pair.comparison(mode(compat));
    comparison.converge();
    const auto nets = net_names(pair, comparison.illegal_net_classes());
    REQUIRE(nets.size() == 1);
    CHECK(nets[0] == Named{{"a"}, {"a", "b"}});
    CHECK(comparison.illegal_device_classes().empty());
  }
}

TEST_CASE("Matched nets next to an illegal device class are listed",
          "[cap:lvs-comparison-algorithm][req:Partition legality]") {
  // NG-HIER-07: netgen lists the matched net pairs of a mismatched device.
  // Here the pfet's drain and gate are swapped; with netgen-compat ON the
  // nets stay matched pairs through the nfet, and each is listed.
  const std::string one = ".subckt top a b c\nM1 a b c c nfet\nM2 a c b b pfet\n.ends\n";
  const std::string two = ".subckt top a b c\nM1 a b c c nfet\nM2 c a b b pfet\n.ends\n";
  for (const bool compat : {true, false}) {
    Pair pair{one, two};
    auto comparison = pair.comparison(mode(compat));
    comparison.converge();
    REQUIRE_FALSE(comparison.illegal_device_classes().empty());
    std::set<std::string> listed;
    for (const auto& named : net_names(pair, comparison.illegal_net_classes())) {
      listed.insert(named.first.begin(), named.first.end());
    }
    CHECK(listed == std::set<std::string>{"a", "b", "c"});
  }
}

TEST_CASE("A matching pair has no mismatch classes", "[cap:lvs-comparison-algorithm][req:Partition legality]") {
  for (const bool compat : {true, false}) {
    Pair pair{kInverter, kInverter};
    auto comparison = pair.comparison(mode(compat));
    comparison.converge();
    CHECK(comparison.illegal_net_classes().empty());
    CHECK(comparison.illegal_device_classes().empty());
    const auto list = comparison.verify(lvs::VerifyOption::none, true);
    CHECK(list.bad_net_classes.empty());
    CHECK(list.bad_element_classes.empty());
  }
  Pair empty{".subckt e A\n.ends\n", ".subckt e A\n.ends\n"};
  CHECK(empty.comparison().illegal_net_classes().empty());
}

TEST_CASE("verify -list carries the mismatch classes", "[cap:lvs-comparison-algorithm][req:verify command]") {
  Pair pair{kOneResistor, kTwoResistors};
  auto comparison = pair.comparison();
  comparison.converge();
  const auto list = comparison.verify(lvs::VerifyOption::none, true);
  CHECK(list.bad_net_classes == comparison.illegal_net_classes());
  CHECK(list.bad_element_classes == comparison.illegal_device_classes());
  CHECK(comparison.verify(lvs::VerifyOption::none, false).bad_net_classes.empty());
}

// --------------------------------------------- equate classes (Q-LVS-29)

TEST_CASE("Equated classes are side-aware", "[cap:lvs-comparison-algorithm][req:Class identity and pin labels]") {
  // Regression (Q-LVS-29, fixed in both modes): equating circuit 1's nfet
  // with circuit 2's nmos_lvt must not rename circuit 1's own nmos_lvt.
  // The earlier both-circuit alias made both circuits two "nfet" devices
  // and called the pair a match.
  const std::string one = ".subckt c y a b vss\nM1 y a vss vss nfet\nM2 y b vss vss nmos_lvt\n.ends\n";
  const std::string two = ".subckt c y a b vss\nM1 y a vss vss nmos_lvt\nM2 y b vss vss nmos_lvt\n.ends\n";
  for (const bool compat : {true, false}) {
    Pair pair{one, two};
    auto options = mode(compat);
    options.equated_classes.emplace_back("nfet", "nmos_lvt");
    CHECK(pair.compare(options).status == lvs::PairStatus::mismatch);

    auto typed = mode(compat);
    typed.equated.push_back(lvs::EquatedClass{{1, "nfet"}, {2, "nmos_lvt"}, {}, false});
    CHECK(pair.compare(typed).status == lvs::PairStatus::mismatch);
  }
}

TEST_CASE("The second class takes the first's identity", "[cap:lvs-comparison-algorithm][req:Class identity and pin labels]") {
  // lvs-setup-file "equate classes": the first-named cell may be circuit 2's.
  Pair pair{".subckt c a b\nM1 a b a a nfet\n.ends\n", ".subckt c a b\nM1 a b a a nmos_lvt\n.ends\n"};
  for (const bool compat : {true, false}) {
    auto options = mode(compat);
    options.equated.push_back(lvs::EquatedClass{{2, "nmos_lvt"}, {1, "nfet"}, {}, false});
    CHECK(pair.compare(options).status == lvs::PairStatus::match);
    auto same_side = mode(compat);
    same_side.equated.push_back(lvs::EquatedClass{{1, "nfet"}, {1, "nmos_lvt"}, {}, false});
    CHECK(pair.compare(same_side).status == lvs::PairStatus::mismatch);  // ignored
    auto wildcard = mode(compat);
    wildcard.equated.push_back(lvs::EquatedClass{{1, "nfet"}, {2, "nmos_lvt"}, {}, true});
    CHECK(pair.compare(wildcard).status == lvs::PairStatus::mismatch);  // a queue correspondence
  }
}

TEST_CASE("A unique identity keeps a same-named class apart",
          "[cap:lvs-comparison-algorithm][req:Class identity and pin labels]") {
  // Q-LVS-29 (fix, both modes): with `-unique` the setup gives both classes
  // a fresh identity, so circuit 2's own nfet is not joined to them.
  const std::string one = ".subckt c y a vss\nM1 y a vss vss nfet\n.ends\n";
  const std::string two = ".subckt c y a vss\nM1 y a vss vss nmos_lvt\nM2 y a vss vss nfet\n.ends\n";
  for (const bool compat : {true, false}) {
    Pair pair{one, two};
    auto plain = mode(compat);
    plain.equated.push_back(lvs::EquatedClass{{1, "nfet"}, {2, "nmos_lvt"}, {}, false});
    CHECK(pair.comparison(plain).summary().device_classes == 1);
    auto unique = mode(compat);
    unique.equated.push_back(lvs::EquatedClass{{1, "nfet"}, {2, "nmos_lvt"}, "nfetQ", false});
    const auto comparison = pair.comparison(unique);
    CHECK(comparison.summary().device_classes == 2);
    CHECK(comparison.summary().illegal_device_classes == 1);  // circuit 2's nfet alone
  }
}

// ------------------------------------------ verdict before arbitrary pairing

namespace {

// NG-ALG-04 without the parallel reduction (`property parallel none`): four
// identical subcell instances between the same four ports.
constexpr std::string_view kFourParallel = R"(.subckt inv A Y VDD VSS
M1 Y A VDD VDD pfet
M2 Y A VSS VSS nfet
.ends
.subckt top A Y VDD VSS
X0 A Y VDD VSS inv
X1 A Y VDD VSS inv
X2 A Y VDD VSS inv
X3 A Y VDD VSS inv
.ends
)";

}  // namespace

TEST_CASE("The verdict counts the symmetries left for arbitrary pairing with netgen-compat ON",
          "[cap:lvs-comparison-algorithm][req:Symmetry resolution]") {
  // Regression (M9 R6, proposed row R6-16; NG-ALG-04): netgen prints the verdict
  // of the name stages; the pair is still resolved, so its result is a
  // unique match.
  Pair pair{kFourParallel, kFourParallel};
  const auto result = pair.compare(mode(true));
  CHECK(logged(result, "Resolving symmetries by net name."));
  CHECK(logged(result, "Netlists match with 1 symmetry."));
  CHECK_FALSE(logged(result, "Netlists match uniquely."));
  CHECK(result.verify == 0);
  CHECK(result.status == lvs::PairStatus::match);
  CHECK(result.matching.devices.size() == 4);
}

TEST_CASE("The verdict follows arbitrary pairing with netgen-compat OFF",
          "[cap:lvs-comparison-algorithm][req:Symmetry resolution]") {
  Pair pair{kFourParallel, kFourParallel};
  const auto result = pair.compare(mode(false));
  CHECK(logged(result, "Netlists match uniquely."));
  CHECK_FALSE(logged(result, "Netlists match with 1 symmetry."));
  CHECK(result.status == lvs::PairStatus::match);
}

// --------------------------------------- round-3 and round-4 scenarios

TEST_CASE("Empty circuit named by its cell", "[cap:lvs-comparison-algorithm][req:Comparison graph]") {
  Pair pair{kInverter, ".subckt empty_lay A\n.ends\n"};
  const auto result = pair.compare();
  CHECK(result.status == lvs::PairStatus::mismatch);
  CHECK(logged(result, "Circuit empty_lay contains no devices."));
  CHECK_FALSE(logged(result, "Circuit 2 contains no devices."));
}

TEST_CASE("Mismatch text only for only and properties", "[cap:lvs-comparison-algorithm][req:verify command]") {
  Pair pair{kOneResistor, kTwoResistors};
  auto comparison = pair.comparison();
  comparison.converge();
  const auto all = comparison.verify(lvs::VerifyOption::all, false);
  CHECK(all.net_report);
  CHECK(all.device_report);
  CHECK(all.lines.empty());
  const auto only = comparison.verify(lvs::VerifyOption::only, false);
  CHECK_FALSE(only.net_report);
  CHECK_FALSE(only.device_report);
  REQUIRE(only.lines.size() == 2);
  CHECK(only.lines[0].text == "Netlists do not match.");
  CHECK(only.lines[1].text == "Port matching may fail to disambiguate symmetries.");
  const auto properties = comparison.verify(lvs::VerifyOption::properties, false);
  REQUIRE(properties.lines.size() == 2);
  CHECK(properties.lines[0].text == "Netlists do not match.");
}

namespace {

void set_w(Pair& pair, std::string_view instance, std::string value) {
  for (auto& device : pair.db.cells.at(pair.two).instances) {
    if (device.name != instance) {
      continue;
    }
    for (auto& property : device.properties.at(0)) {
      if (property.key == "W") {
        property.value = std::move(value);
        return;
      }
    }
  }
  FAIL("no W on " << instance);
}

}  // namespace

TEST_CASE("restart forgets property results", "[cap:lvs-comparison-algorithm][req:Reset and stepping commands]") {
  Pair pair{kInverter, kInverter};
  auto comparison = pair.comparison();
  comparison.converge();
  REQUIRE(comparison.verify(lvs::VerifyOption::unique, false).value == 1);  // the nfet pair passed
  set_w(pair, "nfet:2", "2");
  CHECK(comparison.verify(lvs::VerifyOption::unique, false).value == 1);  // a passed pair is skipped
  REQUIRE_FALSE(comparison.restart().has_value());
  comparison.converge();
  CHECK(comparison.verify(lvs::VerifyOption::unique, false).value == -3);  // checked again
}

TEST_CASE("Failed pair checked again without repeated lines",
          "[cap:lvs-comparison-algorithm][req:Match verification]") {
  // NG-PROP-01: W differs by 5 %; symmetry resolution and the result verify
  // several times, the error is reported once.
  const std::string one = ".subckt c d g s b\nM1 d g s b nfet W=1u L=0.15u\n.ends\n";
  const std::string two = ".subckt c d g s b\nM1 d g s b nfet W=1.05u L=0.15u\n.ends\n";
  Pair pair{one, two};
  auto comparison = pair.comparison();
  const auto resolved = comparison.resolve();
  CHECK(resolved.property_state == lvs::PropertyState::errors);
  CHECK(resolved.property_errors.size() == 1);
  CHECK(comparison.result().property_errors.size() == 1);  // checked again, not added again
  const auto out = comparison.verify(lvs::VerifyOption::properties, false);
  const auto headers = std::count_if(out.lines.begin(), out.lines.end(),
                                     [](const lvs::LogLine& line) { return line.text == "nfet:1 vs. nfet:1:"; });
  CHECK(headers == 1);
}

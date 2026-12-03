// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `iroute route` and the bare `iroute` (capability router-maze-iroute;
// openspec/changes/m10-plot-route tasks.md 11.2): the options and their
// errors (LEG-MZ-24), the endpoints and the prompt-host rule (Q-LEGACY-40,
// LEG-MZ-26, -28), the results (one undo group, the selection, the
// scripting results, LEG-MZ-25), the already-routed report (Q-LEGACY-42,
// one test per mode), the coordinates (Q-LEGACY-45, -122, -123), the
// `-timeout` cancel token (Q-LEGACY-41) and the LEG-MZ-10 sequence that
// crashes Magic (Q-LEGACY-121).
//
// Owner: IROUTE.

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>

#include "hefesto/cmd/prompt.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/route/iroute/commands.hpp"
#include "hefesto/ui/state.hpp"
#include "iroute_session.hpp"
#include "route/iroute/route.hpp"

namespace route = hefesto::route;
using route::test::IrouteSession;
using route::test::Printed;

#define OPTIONS_REQ "[cap:router-maze-iroute][req:iroute route options]"
#define ENDPOINTS_REQ "[cap:router-maze-iroute][req:Route context and endpoints]"
#define RESULTS_REQ "[cap:router-maze-iroute][req:Route results]"
#define TIMEOUT_REQ "[cap:router-maze-iroute][req:Route timeout]"
#define OFF_REQ "[cap:router-maze-iroute][req:iroute behaviour with magic-compat off]"

namespace {

bool contains(const std::string& text, std::string_view part) {
  return text.find(part) != std::string::npos;
}

/// A host that answers each question from a script, counting them.
class ScriptedPrompt final : public hefesto::cmd::PromptHost {
 public:
  explicit ScriptedPrompt(std::size_t answer) : answer_(answer) {}
  std::size_t ask(std::string_view /*question*/, std::span<const std::string> /*answers*/,
                  std::size_t /*default_answer*/) override {
    ++asked;
    return answer_;
  }
  int asked = 0;

 private:
  std::size_t answer_;
};

constexpr std::string_view kNoBox = "Can not use box for dest:  No Box.";

/// LEG-MZ-26's layout: A, B, and metal1 squares at (100, 40) and (100, 80).
constexpr std::string_view kDestinations =
    "magic\ntech routetest\ntimestamp 0\n"
    "<< metal1 >>\nrect 0 0 4 4\nrect 100 0 104 4\nrect 100 40 104 44\nrect 100 80 104 84\n"
    "<< labels >>\nrlabel metal1 0 0 4 4 0 A\nrlabel metal1 100 0 104 4 0 B\n<< end >>\n";

/// LEG-MZ-25's layout: A and E joined, B open, C and D each in a metal1
/// ring under a metal2 cover.
constexpr std::string_view kWalledIn =
    "magic\ntech routetest\ntimestamp 0\n"
    "<< metal1 >>\nrect 0 0 4 4\nrect 100 0 104 4\nrect 200 0 204 4\n"
    "rect 194 -6 210 -4\nrect 194 8 210 10\nrect 194 -4 196 8\nrect 208 -4 210 8\n"
    "rect 300 0 304 4\nrect 294 -6 310 -4\nrect 294 8 310 10\nrect 294 -4 296 8\nrect 308 -4 310 8\n"
    "rect 4 0 20 4\nrect 20 0 24 4\n"
    "<< metal2 >>\nrect 190 -10 214 14\nrect 290 -10 314 14\n"
    "<< labels >>\nrlabel metal1 0 0 4 4 0 A\nrlabel metal1 100 0 104 4 0 B\nrlabel metal1 200 0 204 4 0 C\n"
    "rlabel metal1 300 0 304 4 0 D\nrlabel metal1 20 0 24 4 0 E\n<< end >>\n";

/// Runs `line` under a wall-clock deadline: on timeout the interrupt key
/// stops the route (so the test ends) and the test fails.
Printed run_with_deadline(IrouteSession& s, const std::string& line) {
  auto pending = std::async(std::launch::async, [&s, &line] { return s.run(line); });
  const bool finished = pending.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
  if (!finished) {
    hefesto::ui::state(s.editor).interrupt_pending.store(true);
  }
  Printed p = pending.get();
  hefesto::ui::state(s.editor).interrupt_pending.store(false);
  CHECK(finished);
  return p;
}

}  // namespace

TEST_CASE("iroute route between labels paints, selects and reports success", OPTIONS_REQ RESULTS_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  const std::int64_t before = s.area("metal2");
  const Printed p = s.run("iroute route -slabel A -dlabel B");
  CHECK(p.err.empty());
  CHECK(contains(p.out, "Done Routing.\n"));
  CHECK(p.value() == "Route success");
  CHECK(s.area("metal2") > before);  // metal2 is the cheaper horizontal layer
  REQUIRE(s.editor.selection.def() != nullptr);
  CHECK_FALSE(s.editor.selection.def()->bbox().is_null());
}

TEST_CASE("the route is one undo group", RESULTS_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  const std::int64_t m1 = s.area("metal1");
  const std::int64_t m2 = s.area("metal2");
  REQUIRE(s.run("iroute route -slabel A -dlabel B").value() == "Route success");
  REQUIRE(s.area("metal1") + s.area("metal2") > m1 + m2);
  s.run("undo");
  CHECK(s.area("metal1") == m1);
  CHECK(s.area("metal2") == m2);
}

TEST_CASE("iroute route option errors are Magic's and route nothing", OPTIONS_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  const std::int64_t before = s.area("metal1");
  // LEG-MZ-24's probes and the bad and ambiguous options of LEG-MZ-10.
  const std::pair<std::string_view, std::string_view> cases[] = {
      {"iroute route -foo", "Bad option to 'iroute route':  '-foo'"},
      {"iroute route -d", "Ambiguous option to 'iroute route':  '-d'"},
      {"iroute route -dRect x 0 1 1", "Non coordinate: x"},
      {"iroute route -dRect 0 y 1 1", "Nonnumeric coordinate: y"},
      {"iroute route -dRect 0 0 1", "Incomplete coordinates."},
      {"iroute route -timeout", "No timeout value given."},
      {"iroute route -timeout x", "Noninteger timeout value: x"},
      {"iroute route -slabel", "Missing label."},
      {"iroute route -dlabel", "Missing label."},
      {"iroute route -dLayers", "Missing layer list."},
      {"iroute route -sLayers poly", "No active route layers in start list!"},
      {"iroute route -dLayers poly", "No active route layers in destination list!"},
      {"iroute route -spoint 1 1", kNoBox},
      {"iroute route -sp 1 1 -dr 1 1 2", "Incomplete coordinates."},
  };
  for (const auto& [line, error] : cases) {
    INFO(line);
    const Printed p = s.run(line);
    CHECK(p.err == std::string{error} + "\n");
    CHECK(p.value().empty());
  }
  CHECK(s.area("metal1") == before);
}

TEST_CASE("the last start and destination options win", OPTIONS_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  const Printed p = s.run("iroute route -slabel nosuch -spoint 2 2 -dbox -dlabel B");
  CHECK(p.err.empty());
  CHECK(p.value() == "Route success");
}

TEST_CASE("a start label that is not found routes nothing", ENDPOINTS_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  const Printed p = s.run("iroute route -slabel nosuch -dlabel B");
  CHECK(p.err == "Start label 'nosuch' not found.\n");
  CHECK(p.value().empty());
  CHECK(s.run("iroute route -slabel A -dlabel nosuch").err == "Destination label 'nosuch' not found.\n");
}

TEST_CASE("the bare iroute routes from the cursor to the box", ENDPOINTS_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  const Printed p = s.run("iroute");
  CHECK(p.err == "Can not use cursor as start:  cursor not in layout window.\n");
  CHECK(p.value().empty());
}

TEST_CASE("destinations: the rectangle, the selection and the box", ENDPOINTS_REQ) {
  IrouteSession s;
  s.load(kDestinations);
  // LEG-MZ-26: -dRect in edit coordinates, then the selected metal1, then
  // the box over the square at (100, 80). Magic finds no path to the last on
  // scmos (the golden replay checks that); here only the box is the
  // destination.
  CHECK(s.run("iroute route -sPoint 2 2 -dRect 100 0 104 4").value() == "Route success");
  s.run("box 100 40 104 44");
  s.run("select area metal1");
  CHECK(s.run("iroute route -sPoint 2 2 -dSelection").value() == "Route success");
  s.run("select clear");
  s.run("box 100 80 104 84");
  const Printed p = s.run("iroute route -sPoint 2 2 -dBox");
  CHECK_FALSE(contains(p.err, "Can not use box"));
  CHECK_FALSE(p.value().empty());
}

TEST_CASE("LEG-MZ-26: the third route reaches the box", ENDPOINTS_REQ) {
  // Magic reports Route failure for the third route: its connected-tile
  // marks outlive the second route, so the start tile under (2, 2) is
  // still marked and no start term is added (Q-LEGACY-113, fixed in both
  // modes: the marks live in one route call).
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    IrouteSession s(compat);
    s.load(kDestinations);
    REQUIRE(s.run("iroute route -sPoint 2 2 -dRect 100 0 104 4").value() == "Route success");
    s.run("box 100 40 104 44");
    s.run("select area metal1");
    REQUIRE(s.run("iroute route -sPoint 2 2 -dSelection").value() == "Route success");
    s.run("select clear");
    s.run("box 100 80 104 84");
    const std::int64_t before = s.area("metal1") + s.area("metal2");
    const Printed p = s.run("iroute route -sPoint 2 2 -dBox");
    CHECK(p.value() == "Route success");
    CHECK(s.area("metal1") + s.area("metal2") > before);
  }
}

TEST_CASE("regression: iroute route to a walled-in destination ends without a bloom limit", RESULTS_REQ) {
  // LEG-MZ-25's A to C without its bloomLimit: the search never ended
  // (Q-LEGACY-130, both modes); now it ends before the first bloom.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    IrouteSession s(compat);
    s.load(kWalledIn);
    const std::int64_t before = s.area("metal1") + s.area("metal2");
    s.run("iroute verbosity 2");
    const Printed p = run_with_deadline(s, "iroute route -slabel A -dlabel C");
    CHECK(p.value() == "Route failure");
    CHECK(contains(p.out, "Blms:0(0)"));
    CHECK(contains(p.err, "Route Failed."));
    CHECK(s.area("metal1") + s.area("metal2") == before);
  }
}

TEST_CASE("LEG-MZ-25's sequence: success, two failures and the already-joined pair", RESULTS_REQ OFF_REQ) {
  // A to E are joined by metal1. Magic reports `No reachable destination
  // area!` and `Route unroutable` there only because the marks of the
  // routes before it are still on E's tiles (Q-LEGACY-113); with marks per
  // call the start is on the destination: Q-LEGACY-127's zero-length report.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    IrouteSession s(compat);
    s.load(kWalledIn);
    CHECK(run_with_deadline(s, "iroute route -slabel A -dlabel B").value() == "Route success");
    CHECK(run_with_deadline(s, "iroute route -slabel A -dlabel C").value() == "Route failure");
    CHECK(run_with_deadline(s, "iroute route -slabel D -dlabel B").value() == "Route failure");
    const Printed p = run_with_deadline(s, "iroute route -slabel A -dlabel E");
    CHECK(p.value() == "Route already routed");
    CHECK_FALSE(contains(p.out, "No reachable destination area!"));
    if (compat) {
      // One line per initial path on the destination (the start point and
      // its initial contact), then irRoute's.
      CHECK(contains(p.err, "Zero length route!\n"));
      CHECK(p.err.ends_with("Route Failed.\n"));
    } else {
      CHECK(p.err.empty());
      CHECK(contains(p.out, "Already routed.\n"));
    }
  }
}

TEST_CASE("a destination with no routable area is unroutable", RESULTS_REQ) {
  // MZRoute's early exit: no destination tile of an active route type, so
  // no alignment is recorded (mzMain.c:766-773).
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    IrouteSession s(compat);
    s.load(route::test::kTwoLabels);
    s.run("iroute layers metal1 active 0");
    const Printed p = run_with_deadline(s, "iroute route -slabel A -dlabel B");
    CHECK(contains(p.out, "No reachable destination area!"));
    CHECK(p.value() == "Route unroutable");
  }
}

TEST_CASE("several nodes at the start point: a session that cannot ask connects the first", ENDPOINTS_REQ) {
  // Q-LEGACY-40 (replicate, LEG-MZ-28): the lines are printed, the empty
  // answer is taken and the route starts on metal2, the first candidate.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    IrouteSession s(compat);
    s.load(route::test::kTwoNodes);
    hefesto::cmd::HeadlessPromptHost headless;
    s.editor.prompt = &headless;
    const std::int64_t m2 = s.area("metal2");
    const Printed p = s.run("iroute route -sPoint 2 2 -dlabel B");
    CHECK(contains(p.out, "Multiple nodes present at start point:  metal2  metal1\nConnect to metal2? [yes] "));
    CHECK(contains(p.out, "Done Routing."));
    CHECK(p.value() == "Route success");
    CHECK(s.area("metal2") > m2);
    s.editor.prompt = nullptr;
  }
}

TEST_CASE("several nodes at the start point: a host that can ask is asked", ENDPOINTS_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoNodes);
  ScriptedPrompt no(0);  // "no" to metal2: metal1, the last candidate, is taken without asking
  s.editor.prompt = &no;
  const std::int64_t m2 = s.area("metal2");
  const Printed p = s.run("iroute route -sPoint 2 2 -dlabel B");
  CHECK(no.asked == 1);
  CHECK(p.value() == "Route success");
  CHECK(s.area("metal2") == m2);
  s.editor.prompt = nullptr;
}

TEST_CASE("already routed with magic-compat on reports Route Failed.", RESULTS_REQ OFF_REQ) {
  IrouteSession s(true);
  s.load(route::test::kConnected);
  const std::int64_t before = s.area("metal1");
  const Printed p = s.run("iroute route -slabel A -dlabel B");
  CHECK(p.err == "Zero length route!\nRoute Failed.\n");  // the engine's line, then irRoute's
  CHECK_FALSE(contains(p.out, "Already routed."));
  CHECK(p.value() == "Route already routed");
  CHECK(s.area("metal1") == before);
}

TEST_CASE("already routed with magic-compat off reports Already routed.", RESULTS_REQ OFF_REQ) {
  IrouteSession s(false);
  s.load(route::test::kConnected);
  const std::int64_t before = s.area("metal1");
  const Printed p = s.run("iroute route -slabel A -dlabel B");
  CHECK(p.err.empty());
  CHECK(contains(p.out, "Already routed.\n"));
  CHECK(p.value() == "Route already routed");
  CHECK(s.area("metal1") == before);
  // Regression: the line carries its own code, ROUTE-IROUTE-013.
  bool coded = false;
  for (const auto& r : p.results) {
    for (const auto& d : r.diagnostics) {
      coded = coded || (d.code == "ROUTE-IROUTE-013" && d.text == "Already routed." &&
                        d.severity == hefesto::diag::Severity::info);
    }
  }
  CHECK(coded);
  // Information: dropped at verbosity 0.
  s.run("iroute verbosity 0");
  CHECK_FALSE(contains(s.run("iroute route -slabel A -dlabel B").out, "Already routed."));
}

TEST_CASE("report_already_routed is the Q-LEGACY-42 branch point", OFF_REQ) {
  CHECK(route::iroute::report_already_routed(true).error);
  CHECK(route::iroute::report_already_routed(true).text == "Route Failed.");
  CHECK_FALSE(route::iroute::report_already_routed(false).error);
  CHECK(route::iroute::report_already_routed(false).text == "Already routed.");
}

TEST_CASE("LEG-MZ-10's probes after a failed label lookup report the already-routed result", OPTIONS_REQ RESULTS_REQ) {
  // Magic exits 139 in the third probe (Q-LEGACY-121). Hefesto never had
  // that crash (every engine call owns its state, Q-LEGACY-113); this
  // covers the sequence, it is not the regression test of a fix.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    IrouteSession s(compat);
    s.load(route::test::kConnected);
    CHECK(s.run("iroute route -foo").err == "Bad option to 'iroute route':  '-foo'\n");
    CHECK(s.run("iroute route -slabel nosuch -dlabel B").err == "Start label 'nosuch' not found.\n");
    CHECK(s.run("iroute route -slabel A -dlabel B").value() == "Route already routed");
    CHECK(s.run("iroute route -slabel A -dlabel B").value() == "Route already routed");
  }
}

TEST_CASE("route coordinates with magic-compat on are read as Magic reads them", OPTIONS_REQ OFF_REQ) {
  // Q-LEGACY-45 as Magic's code reads (Q-LEGACY-126): StrIsNumeric then
  // cmdParseCoord, so a word strtod starts reading passes, `1um` included
  // (LEG-MZ-24), and one that cmdParseCoord cannot read is 0 with a warning.
  const hefesto::cmd::CoordinateUnits units;
  hefesto::diag::CollectingSink sink;
  CHECK(route::iroute::parse_route_coord("12", units, hefesto::cmd::Axis::x, true, &sink) == 12);
  CHECK_FALSE(route::iroute::parse_route_coord("x", units, hefesto::cmd::Axis::x, true, &sink).has_value());
  CHECK_FALSE(route::iroute::parse_route_coord("(2+3)", units, hefesto::cmd::Axis::x, true, &sink).has_value());
  CHECK(route::iroute::parse_route_coord("4i", units, hefesto::cmd::Axis::x, true, &sink) == 4);
}

TEST_CASE("route coordinates with magic-compat off take the standard parser's forms", OPTIONS_REQ OFF_REQ) {
  hefesto::cmd::CoordinateUnits units;
  units.magic_compat = false;
  CHECK(route::iroute::parse_route_coord("12", units, hefesto::cmd::Axis::x, false, nullptr) == 12);
  CHECK(route::iroute::parse_route_coord("4i", units, hefesto::cmd::Axis::x, false, nullptr) == 4);
  CHECK_FALSE(route::iroute::parse_route_coord("x", units, hefesto::cmd::Axis::x, false, nullptr).has_value());
}

TEST_CASE("regression: a route coordinate outside the usable plane is refused", OPTIONS_REQ) {
  // Q-LEGACY-122 (both modes): Magic's cmdParseCoord wraps or saturates.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    hefesto::cmd::CoordinateUnits units;
    units.magic_compat = compat;
    CHECK_FALSE(route::iroute::parse_route_coord("1e300", units, hefesto::cmd::Axis::x, compat, nullptr).has_value());
    CHECK_FALSE(route::iroute::parse_route_coord("inf", units, hefesto::cmd::Axis::x, compat, nullptr).has_value());
    // An in-plane leading number whose expression or unit conversion wraps
    // 32 bits: 5e9 would wrap to 705032704, inside the plane.
    CHECK_FALSE(
        route::iroute::parse_route_coord("1000000000*5", units, hefesto::cmd::Axis::x, compat, nullptr).has_value());
    units.cif_scale = std::array<std::int64_t, 2>{1, 1};  // 1 um = 100 internal units
    CHECK(route::iroute::parse_route_coord("2um", units, hefesto::cmd::Axis::x, compat, nullptr) == 200);
    CHECK_FALSE(route::iroute::parse_route_coord("40000000um", units, hefesto::cmd::Axis::x, compat, nullptr).has_value());
    IrouteSession s(compat);
    s.load(route::test::kTwoLabels);
    CHECK(s.run("iroute route -spoint 1e300 0 -dlabel B").err == "Nonnumeric coordinate: 1e300\n");
    CHECK(s.run("iroute route -sPoint 1000000000*5 0 -dlabel B").err == "Nonnumeric coordinate: 1000000000*5\n");
  }
}

TEST_CASE("an inverted -dRect is ordered in both modes", OPTIONS_REQ OFF_REQ) {
  // Q-LEGACY-123: Magic's GeoTransRect orders the corners.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    IrouteSession s(compat);
    s.load(route::test::kTwoLabels);
    CHECK(s.run("iroute route -sPoint 2 2 -dRect 104 4 100 0").value() == "Route success");
  }
}

TEST_CASE("a route with -timeout finishes and leaves no deadline behind", TIMEOUT_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  CHECK(s.run("iroute route -timeout 30 -slabel A -dlabel B").value() == "Route success");
  CHECK_FALSE(hefesto::ui::state(s.editor).interrupt_pending.load());
}

TEST_CASE("the cancel token fires at its deadline and on the interrupt key", TIMEOUT_REQ) {
  std::atomic<bool> interrupt{false};
  {
    const route::iroute_detail::CancelToken none(interrupt, std::nullopt);
    CHECK(none.flag() == &interrupt);
  }
  {
    const route::iroute_detail::CancelToken token(interrupt, 1);
    CHECK_FALSE(token.flag()->load());
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!token.flag()->load() && std::chrono::steady_clock::now() < until) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(token.flag()->load());
    CHECK(token.timed_out());
  }
  CHECK_FALSE(interrupt.load());  // the deadline never touches the session's flag
  {
    const route::iroute_detail::CancelToken token(interrupt, 60);
    interrupt.store(true);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!token.flag()->load() && std::chrono::steady_clock::now() < until) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(token.flag()->load());
    CHECK_FALSE(token.timed_out());
  }
}

TEST_CASE("an interrupted search reports Route Interrupted!", RESULTS_REQ TIMEOUT_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  hefesto::ui::state(s.editor).interrupt_pending.store(true);
  const Printed p = s.run("iroute route -slabel A -dlabel B");
  CHECK(contains(p.err, "Route Interrupted!"));
  CHECK(p.value() == "Route interrupted");
  hefesto::ui::state(s.editor).interrupt_pending.store(false);
}

TEST_CASE("a route stopped by the interrupt key is counted for mazeroute", RESULTS_REQ OFF_REQ) {
  // Q-SCRIPT-61 OFF reads the count: the key stops a route, the deadline
  // and the memory limit do not count. A finished route does not count.
  IrouteSession s(false);
  s.load(route::test::kTwoLabels);
  hefesto::ui::state(s.editor).interrupt_pending.store(true);
  CHECK(s.run("iroute route -slabel A -dlabel B").value() == "Route interrupted");
  CHECK(s.editor.iroute.user_interrupts == 1);
  hefesto::ui::state(s.editor).interrupt_pending.store(false);
  REQUIRE(s.run("iroute route -timeout 30 -slabel A -dlabel B").value() == "Route success");
  CHECK(s.editor.iroute.user_interrupts == 1);
}

TEST_CASE("verbosity 2 prints the search statistics", RESULTS_REQ) {
  IrouteSession s;
  s.load(route::test::kTwoLabels);
  s.run("iroute verbosity 2");
  const Printed p = s.run("iroute route -slabel A -dlabel B");
  CHECK(contains(p.out, "Blms:"));
  CHECK(p.value() == "Route success");
}

TEST_CASE("verbosity 2 with magic-compat off prints the search-memory peak", RESULTS_REQ OFF_REQ) {
  // Magic prints no such line: with magic-compat ON the output stays Magic's.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    IrouteSession s(compat);
    s.load(route::test::kTwoLabels);
    s.run("iroute verbosity 2");
    const Printed p = s.run("iroute route -slabel A -dlabel B");
    CHECK(p.value() == "Route success");
    const std::size_t at = p.out.find("  Search memory peak: ");
    CHECK((at != std::string::npos) == !compat);
    if (at != std::string::npos) {
      CHECK(p.out.find(" bytes\nDone Routing.\n", at) != std::string::npos);
      CHECK(p.out.find("peak: 0 bytes", at) == std::string::npos);
    }
  }
}

TEST_CASE("verbosity 1 prints no search-memory peak", RESULTS_REQ OFF_REQ) {
  IrouteSession s(false);
  s.load(route::test::kTwoLabels);
  CHECK_FALSE(contains(s.run("iroute route -slabel A -dlabel B").out, "Search memory peak"));
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Providers, their fallbacks and the LVS adapter (openspec/changes/
// m13-tapeout-signoff tasks.md 10.1-10.3; design D6, Q-TAPEOUT-42, -64,
// -92). The LVS JSON fixtures follow capability lvs-reports "JSON file".
//
// Owner: PROVIDERS.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <unistd.h>
#include <string>

#include "../round2_fixture.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/signoff/providers/evaluators.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"
#include "hefesto/tapeout/signoff/providers/tapeout_providers.hpp"

using namespace signoff_test;

namespace {

constexpr std::string_view kMatch = R"([
  {
   "name": [
      "top",
      "top"
   ],
   "devices": [
       [
         ["nfet", 2],
         ["pfet", 2 ]
       ], [
         ["nfet", 2 ],
         ["pfet", 2 ]
       ]
   ],
   "nets": [
    5,
    5
   ],
   "badnets": [
   ],
   "badelements": [
   ],
   "pins": [
      [
        "a",
        "y"
      ], [
        "a",
        "y"
      ]
   ]
  }
]
)";

std::string mismatch() {
  std::string text{kMatch};
  text.replace(text.find("    5,\n    5"), 12, "    5,\n    4");
  return text;
}

template <typename Interface>
class FakeProvider final : public Interface {
 public:
  explicit FakeProvider(so::Result result) : result_(result) {}
  so::ProviderOutcome run(const so::ProviderInput& input) override {
    saw_records = input.records != nullptr;
    so::ProviderOutcome outcome;
    outcome.result = result_;
    outcome.messages.push_back(so::Message{"TEST-PROVIDER-001", "from the provider", std::nullopt});
    return outcome;
  }
  bool saw_records = false;

 private:
  so::Result result_;
};

}  // namespace

TEST_CASE("LVS mismatch", "[cap:tapeout-signoff-checklist][req:LVS item]") {
  auto pairs = so::read_lvs_json(mismatch());
  REQUIRE(pairs.ok());
  REQUIRE(pairs.value().size() == 1);
  CHECK_FALSE(pairs.value().front().unique_match);
  so::ItemSpec spec;
  spec.id = "lvs";
  const auto outcome = so::lvs_outcome(pairs.value(), spec);
  CHECK(outcome.result == so::Result::fail);
  CHECK(outcome.messages.front().text == "top vs top: nets differ");
  auto clean = so::read_lvs_json(kMatch);
  REQUIRE(clean.ok());
  CHECK(so::lvs_outcome(clean.value(), spec).result == so::Result::pass);
  CHECK(so::lvs_outcome({}, spec).result == so::Result::fail);  // an empty file is no match
}

TEST_CASE("the LVS JSON reader refuses malformed files and the 256 MiB cap",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  CHECK(so::kMaxProviderFileBytes == std::size_t{256} << 20U);
  CHECK(so::read_lvs_json(kMatch, kMatch.size()).ok());
  CHECK(so::read_lvs_json(kMatch, kMatch.size() - 1).error().code == "TAPEOUT-SIGNOFF-403");
  CHECK(so::read_lvs_json("{}").error().code == "TAPEOUT-SIGNOFF-404");
  CHECK(so::read_lvs_json("[{\"name\": [1, 2]}]").error().code == "TAPEOUT-SIGNOFF-404");
  CHECK(so::read_lvs_json(std::string(70, '[') + std::string(70, ']')).error().code == "TAPEOUT-SIGNOFF-404");
}

TEST_CASE("No reference netlist on a generic profile", "[cap:tapeout-signoff-checklist][req:Results from other capabilities]") {
  auto profile = so::generic_profile("sky130");
  REQUIRE(profile.has_value());
  DefaultRun f{*profile};
  const auto run = f.run();
  const auto& lvs = DefaultRun::item(run, "lvs");
  CHECK(lvs.result == so::Result::not_applicable);
  CHECK(lvs.messages.front().code == "TAPEOUT-SIGNOFF-402");
}

TEST_CASE("a profile that requires LVS without a netlist is not-run naming the setting",
          "[cap:tapeout-signoff-checklist][req:Results from other capabilities]") {
  auto profile = profile_with("sky130", {"lvs"});
  profile.requirements.lvs = true;
  DefaultRun f{profile};
  const auto run = f.run();
  const auto& lvs = DefaultRun::item(run, "lvs");
  for (const auto& m : lvs.messages) {
    UNSCOPED_INFO(m.code << ": " << m.text);
  }
  CHECK(lvs.result == so::Result::not_run);
  CHECK(has_message(lvs, "-netlist"));
}

TEST_CASE("Density provider missing", "[cap:tapeout-signoff-checklist][req:Results from other capabilities]") {
  DefaultRun f{profile_with("sky130", {"density", "em-ir"})};
  const auto run = f.run();
  const auto& density = DefaultRun::item(run, "density");
  CHECK(density.result == so::Result::not_run);
  CHECK(density.messages.front().code == "TAPEOUT-SIGNOFF-401");
  CHECK(has_message(density, "not available in this build"));
  CHECK(DefaultRun::item(run, "em-ir").result == so::Result::not_run);
  CHECK_FALSE(so::evaluate_ready(run, f.request.profile, so::WaiverEvaluation{}).ready);
}

TEST_CASE("a registered provider replaces its fallback, one per interface",
          "[cap:tapeout-signoff-checklist][req:Results from other capabilities]") {
  auto profile = profile_with("sky130", {"seal-ring", "fill", "density", "lvs", "em-ir"});
  profile.requirements.seal_ring = true;
  DefaultRun f{profile};
  auto density = std::make_shared<FakeProvider<so::DensityProvider>>(so::Result::pass);
  auto fill = std::make_shared<FakeProvider<so::FillStatusProvider>>(so::Result::pass);
  auto seal = std::make_shared<FakeProvider<so::SealRingProvider>>(so::Result::pass);
  auto lvs = std::make_shared<FakeProvider<so::LvsProvider>>(so::Result::fail);
  auto emir = std::make_shared<FakeProvider<so::ReliabilityProvider>>(so::Result::warning);
  f.context.providers.set_density(density);
  f.context.providers.set_fill_status(fill);
  f.context.providers.set_seal_ring(seal);
  f.context.providers.set_lvs(lvs);
  f.context.providers.set_reliability(emir);
  const auto run = f.run();
  CHECK(DefaultRun::item(run, "density").result == so::Result::pass);
  CHECK(DefaultRun::item(run, "fill").result == so::Result::pass);
  CHECK(DefaultRun::item(run, "seal-ring").result == so::Result::pass);  // the fallback would fail
  CHECK(DefaultRun::item(run, "lvs").result == so::Result::fail);
  CHECK(DefaultRun::item(run, "em-ir").result == so::Result::warning);
  CHECK(has_message(DefaultRun::item(run, "seal-ring"), "from the provider"));
  CHECK(density->saw_records);  // providers see the structure table of the shared pass
}

namespace {

Bytes filled_chip(bool with_fill) {
  GdsBuilder b;
  if (with_fill) {
    b.begin("chip_fill").rect(34, 5, 0, 0, 1000, 1000).end();
  }
  b.begin("chip").rect(34, 0, 5000, 0, 6000, 1000);
  if (with_fill) {
    b.sref("chip_fill", 0, 0);
  }
  b.end();
  return b.finish();
}

}  // namespace

TEST_CASE("the fill item follows the known fill status of the written layout",
          "[cap:tapeout-signoff-checklist][req:Density, fill and seal ring items]") {
  namespace fill = hefesto::tapeout::fill;
  struct Expect {
    bool with_fill;
    fill::FillStatus status;
    so::Severity severity;
    so::Result result;
    std::string_view code;  // of the last message
  };
  for (const Expect& e : {
           Expect{true, fill::FillStatus::current, so::Severity::blocking, so::Result::pass, "TAPEOUT-SIGNOFF-143"},
           Expect{true, fill::FillStatus::stale, so::Severity::blocking, so::Result::fail, "TAPEOUT-SIGNOFF-407"},
           Expect{true, fill::FillStatus::stale, so::Severity::warning, so::Result::warning, "TAPEOUT-SIGNOFF-407"},
           Expect{true, fill::FillStatus::none, so::Severity::blocking, so::Result::warning, "TAPEOUT-SIGNOFF-141"},
           // A status never hides a missing fill cell.
           Expect{false, fill::FillStatus::current, so::Severity::blocking, so::Result::fail, "TAPEOUT-SIGNOFF-140"},
       }) {
    INFO(e.with_fill << " " << static_cast<int>(e.status) << " " << static_cast<int>(e.severity));
    auto profile = profile_with("gf180mcu", {"top-cell", "fill"});
    profile.requirements.fill = true;
    profile.checks.back().severity = e.severity;
    DefaultRun f{profile, filled_chip(e.with_fill)};
    f.context.providers.set_fill_status(std::make_shared<so::FillStateProvider>(e.status));
    const auto run = f.run();
    const auto& item = DefaultRun::item(run, "fill");
    CHECK(item.result == e.result);
    REQUIRE_FALSE(item.messages.empty());
    CHECK(item.messages.back().code == e.code);
  }
  auto profile = profile_with("gf180mcu", {"fill"});
  DefaultRun f{profile, filled_chip(true)};
  f.context.providers.set_fill_status(std::make_shared<so::FillStateProvider>(fill::FillStatus::stale));
  CHECK(DefaultRun::item(f.run(), "fill").result == so::Result::not_applicable);  // the profile needs no fill
}

TEST_CASE("the fill item uses the record of the session's own gds write",
          "[cap:tapeout-signoff-checklist][req:Density, fill and seal ring items]") {
  namespace fill = hefesto::tapeout::fill;
  auto profile = profile_with("gf180mcu", {"top-cell", "fill"});
  profile.requirements.fill = true;
  for (const auto status : {fill::FillStatus::current, fill::FillStatus::stale}) {
    for (const bool same_file : {true, false}) {
      DefaultRun f{profile, filled_chip(true)};
      const auto identity = so::compute_input_identity(f.context.files, f.request.input);
      REQUIRE(identity.ok());
      auto written = std::make_shared<fill::WrittenLayouts>();
      // Another path on purpose: only the SHA-256 identifies the file.
      written->entries.push_back({"/elsewhere.gds", identity.value().size,
                                  same_file ? identity.value().sha256 : std::string(64, '0'), status, {}});
      f.context.providers.set_fill_status(std::make_shared<so::WrittenFillProvider>(written));
      const auto run = f.run();
      const auto& item = DefaultRun::item(run, "fill");
      const auto known = status == fill::FillStatus::current ? so::Result::pass : so::Result::fail;
      CHECK(item.result == (same_file ? known : so::Result::warning));
      CHECK((item.messages.back().code == "TAPEOUT-SIGNOFF-141") == !same_file);  // freshness unknown
    }
  }
}

TEST_CASE("the density item names the rules that were not measured",
          "[cap:tapeout-signoff-checklist][req:Density, fill and seal ring items]") {
  namespace fill = hefesto::tapeout::fill;
  fill::DensityReport report;
  fill::RuleResult slit;
  slit.rule_id = "Slt.i_M1";
  slit.scope = fill::RuleScope::region;
  slit.checked = false;
  slit.blocking = false;
  report.rules = {slit};
  report.notes = {hefesto::diag::make("TAPEOUT-DENSITY-008", "Not measured: Slt.i_M1; only the PDK's deck checks these rules.")};
  const auto item = so::density_item_outcome(report, so::ItemSpec{}, "chip");
  REQUIRE(item.messages.size() == 1);
  CHECK(item.messages.front().text.starts_with("Not measured: Slt.i_M1;"));
}

TEST_CASE("wafer.space without seal ring", "[cap:tapeout-signoff-checklist][req:Density, fill and seal ring items]") {
  auto profile = profile_with("gf180mcu", {"seal-ring"});
  profile.requirements.seal_ring = true;
  DefaultRun f{profile, one_rect_gds("chip_top", 34, 0)};
  const auto run = f.run();
  const auto& item = DefaultRun::item(run, "seal-ring");
  CHECK(item.result == so::Result::fail);
  CHECK(has_message(item, "requires a seal ring"));
}

TEST_CASE("the seal ring fallback recognises a recipe cell and the 167/5 marker",
          "[cap:tapeout-signoff-checklist][req:Density, fill and seal ring items]") {
  auto profile = profile_with("gf180mcu", {"seal-ring"});
  profile.requirements.seal_ring = true;
  {
    GdsBuilder b;
    b.begin("sub").rect(167, 5, 0, 0, 10, 10).end();
    b.begin("chip_top").sref("sub", 0, 0).end();
    DefaultRun f{profile, b.finish()};
    CHECK(DefaultRun::item(f.run(), "seal-ring").result == so::Result::pass);  // marker anywhere below the top
  }
  {
    GdsBuilder b;
    b.begin("sealring_complete").rect(34, 0, 0, 0, 10, 10).end();
    b.begin("chip_top").sref("sealring_complete", 0, 0).end();
    DefaultRun f{profile_with("sky130", {"seal-ring"}), b.finish()};
    f.request.profile.requirements.seal_ring = true;
    CHECK(DefaultRun::item(f.run(), "seal-ring").result == so::Result::pass);  // a recipe top cell
  }
}

TEST_CASE("register_builtin_providers registers the LVS command provider",
          "[cap:tapeout-signoff-checklist][req:LVS item]") {
  so::ProviderRegistry registry;
  REQUIRE(so::register_builtin_providers(registry).ok());
  CHECK(dynamic_cast<so::LvsCommandProvider*>(registry.lvs()) != nullptr);
  CHECK(so::netgen_setup_path("sky130A") == "libs.tech/netgen/sky130A_setup.tcl");
}

namespace {

std::string read_text(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void check_buf_mismatch(const std::vector<so::LvsPairSummary>& pairs) {
  REQUIRE(pairs.size() == 1);  // the device classes' pin lists carry no pair
  CHECK(pairs.front().layout_cell == "buf");
  CHECK(pairs.front().reference_cell == "buf");
  CHECK_FALSE(pairs.front().unique_match);
  const auto& problems = pairs.front().problems;
  CHECK(std::find(problems.begin(), problems.end(), "nets differ") != problems.end());
  CHECK(std::find(problems.begin(), problems.end(), "badnets listed") != problems.end());
  so::ItemSpec spec;
  spec.id = "lvs";
  CHECK(so::lvs_outcome(pairs, spec).result == so::Result::fail);
}

}  // namespace

// Round 3 (tasks.md 10.2; Q-TAPEOUT-327): netgen's JSON file, which the
// lvs command writes in the same format, lists each device class's pin
// comparison as an object with only `pins` before the circuit pairs. The
// reader refused such a file ("no name pair"), so the LVS item of a real
// run was not-run. TAPEOUT-SIGNOFF-14's captured netgen file and a real
// `lvs -json` run of Hefesto on the case's netlists both classify as one
// non-unique pair (the merged net), as the reference does.
TEST_CASE("TAPEOUT-SIGNOFF-14 replay: the LVS JSON of netgen and of lvs give the one mismatching pair",
          "[cap:tapeout-signoff-checklist][req:LVS item]") {
  const std::filesystem::path base = std::filesystem::path{HEFESTO_SOURCE_DIR} / "tests/golden/TAPEOUT/TAPEOUT-SIGNOFF-14";
  if (!std::filesystem::exists(base / "expected/buf.comp.json")) {
    SKIP("TAPEOUT-SIGNOFF-14 not captured");
  }
  auto captured = so::read_lvs_json(read_text(base / "expected/buf.comp.json"));
  REQUIRE(captured.ok());
  check_buf_mismatch(captured.value());

  // A device class whose pins differ is a problem of the run.
  auto pins = so::read_lvs_json(R"([{"pins": [["1", "2"], ["1", "3"]]}])");
  REQUIRE(pins.ok());
  REQUIRE(pins.value().size() == 1);
  CHECK(pins.value().front().problems == std::vector<std::string>{"pins differ"});

  // The real lvs command on the case's netlists, with the pinned setup file when the PDK has it.
  const std::filesystem::path out =
      std::filesystem::temp_directory_path() / ("hefesto-signoff-lvs14-" + std::to_string(::getpid()));
  std::filesystem::create_directories(out);
  const std::filesystem::path setup = std::filesystem::path{HEFESTO_SOURCE_DIR} /
                                      ".cache/pdks/ciel/sky130/versions/5740c4a81c42f9fe4af5ef2ee258a99151053d28/"
                                      "sky130A/libs.tech/netgen/sky130A_setup.tcl";
  platform::PortableServices services{platform::PortableOptions{{}, {}, false, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  REQUIRE(hefesto::cmd::register_all_commands(registry));
  hefesto::cmd::Dispatcher dispatcher{registry, services.view(), project, script};
  hefesto::cmd::Invocation inv;
  inv.name = "lvs";
  inv.args = {(base / "input/layout.spice").string() + " buf", (base / "input/schematic.spice").string() + " buf",
              std::filesystem::exists(setup) ? setup.string() : std::string{}, (out / "comp.out").string(), "-json"};
  (void)dispatcher.execute(inv);  // a mismatch fails the command; the JSON file decides
  REQUIRE(std::filesystem::exists(out / "comp.json"));
  auto ran = so::read_lvs_json(read_text(out / "comp.json"));
  std::filesystem::remove_all(out);
  REQUIRE(ran.ok());
  check_buf_mismatch(ran.value());
}

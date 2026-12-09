// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Providers, their fallbacks and the LVS adapter (openspec/changes/
// m13-tapeout-signoff tasks.md 10.1-10.3; design D6, Q-TAPEOUT-42, -64,
// -92). The LVS JSON fixtures follow capability lvs-reports "JSON file".
//
// Owner: PROVIDERS.

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>

#include "../round2_fixture.hpp"
#include "hefesto/tapeout/signoff/providers/evaluators.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"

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

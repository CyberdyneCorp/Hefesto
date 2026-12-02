// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The structural items driven by run_signoff on real files (tasks.md 4.2):
// one scan per run shared by the structural evaluators, the stop rule after
// a failing top-cell item, and a scan failure reported on item 1.
//
// Owner: STRUCT (openspec/changes/m13-tapeout-signoff design D3).

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>

#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/tapeout/signoff/structure/evaluators.hpp"
#include "structure_fixture.hpp"

using namespace signoff_test;
namespace so = hefesto::tapeout::signoff;
namespace platform = hefesto::platform;

namespace {

struct StructureRun {
  platform::MemoryFileSystem files;
  platform::FixedClock clock{std::chrono::system_clock::time_point{std::chrono::seconds{1'796'206'830}}};
  so::RunContext context{files, clock};
  so::RunRequest request;

  explicit StructureRun(const Bytes& input, const std::string& name = "top.gds") {
    request.input = "/proj/" + name;
    request.out_base = "/proj/signoff";
    request.profile.id = "test";
    request.profile.version = 1;
    request.profile.pdk.family = "sky130";
    request.pdk = so::PdkPin{"sky130", "sky130A", "0fe599b2"};
    context.hefesto_version = "0.0.1";
    (void)files.create_directories("/proj");
    (void)files.write_atomic(request.input, std::string(reinterpret_cast<const char*>(input.data()), input.size()));
    st::add_structure_evaluators(context);
  }

  const so::ItemResult& item(const so::RunResult& run, std::string_view id) const {
    for (const so::ItemResult& i : run.items) {
      if (i.id == id) {
        return i;
      }
    }
    throw std::runtime_error("no item " + std::string(id));
  }
};

}  // namespace

TEST_CASE("Stop on missing top cell with a real file",
          "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  StructureRun r(fixture("two_tops.gds"));
  const auto run = so::run_signoff(r.request, r.context);
  REQUIRE(run.ok());
  const so::ItemResult& top = r.item(run.value(), "top-cell");
  CHECK(top.result == so::Result::fail);
  CHECK(top.messages.front().text == "Found 2 top-level structures: alpha beta");
  for (std::size_t i = 1; i < run.value().items.size(); ++i) {
    INFO(run.value().items[i].id);
    CHECK(run.value().items[i].result == so::Result::not_run);
  }
}

TEST_CASE("the structural evaluators read one table and report every structural item",
          "[cap:tapeout-signoff-checklist][req:Sign-off run isolation and execution]") {
  StructureRun r(fixture("vendor_path.gds"));
  r.request.profile.requirements.seal_ring = true;
  const auto run = so::run_signoff(r.request, r.context);
  REQUIRE(run.ok());
  CHECK(r.item(run.value(), "top-cell").result == so::Result::pass);
  CHECK(r.item(run.value(), "top-name").result == so::Result::not_applicable);
  CHECK(r.item(run.value(), "zero-area").result == so::Result::fail);
  CHECK(r.item(run.value(), "off-grid").result == so::Result::pass);
  CHECK(r.item(run.value(), "seal-ring").result == so::Result::fail);
  CHECK(r.item(run.value(), "cell-names").result == so::Result::pass);
}

TEST_CASE("a gzip input runs the structural items on its decompressed records",
          "[cap:tapeout-signoff-checklist][req:Sign-off input identity and freshness]") {
  StructureRun r(fixture("layout.gds.gz"), "layout.gds.gz");
  r.request.profile.top.equals_file_stem = true;
  r.request.profile.top.literal = "chip";
  const auto run = so::run_signoff(r.request, r.context);
  REQUIRE(run.ok());
  CHECK(r.item(run.value(), "top-cell").result == so::Result::pass);
  const so::ItemResult& name = r.item(run.value(), "top-name");
  CHECK(name.result == so::Result::fail);
  CHECK(name.messages.front().text == "expected layout, got chip");
}

TEST_CASE("a malformed input fails item 1 with the scan diagnostic",
          "[cap:tapeout-signoff-checklist][req:Sign-off input safety and limits]") {
  GdsBuilder b;
  b.begin("top").rect(1, 0, 0, 0, 1, 1);
  StructureRun r(b.unfinished());
  const auto run = so::run_signoff(r.request, r.context);
  REQUIRE(run.ok());
  const so::ItemResult& top = r.item(run.value(), "top-cell");
  CHECK(top.result == so::Result::fail);
  CHECK(top.messages.front().code == "TAPEOUT-SIGNOFF-100");
}

TEST_CASE("Malformed stream framing", "[cap:tapeout-signoff-checklist][req:Top-cell rules]") {
  // Q-TAPEOUT-85: strict framing; a structure without ENDSTR stops the run at item 1.
  GdsBuilder b;
  b.begin("top").rect(1, 0, 0, 0, 1, 1);
  StructureRun r(b.unfinished());
  const auto run = so::run_signoff(r.request, r.context);
  REQUIRE(run.ok());
  CHECK(r.item(run.value(), "top-cell").messages.front().code == "TAPEOUT-SIGNOFF-100");
  CHECK(r.item(run.value(), "top-name").result == so::Result::not_run);
  CHECK(r.item(run.value(), "magic-drc").result == so::Result::not_run);
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The round-3 port adapters (openspec/changes/m13-tapeout-shuttle task
// 11.1; Q-TAPEOUT-330, -331, -332), each run through the real
// implementation of its parallel change on a small input:
// - ChecklistSignoffPort runs tapeout::signoff::run_signoff on a one-cell
//   GDS written to disk and maps the run to the profile's checks;
// - SealRingSessionPort runs tapeout::sealring::place::seal_into on the
//   synthetic sky130A PDK of the seal-ring tests and leaves the ring in the
//   assembled top;
// - an existing seal-ring cell passes the step even with an available port.
// Each test runs in both magic-compat modes; the results are the same.
//
// Owner: INTEGRATION.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "../../sealring/sealring_fixture.hpp"
#include "../../signoff/structure/structure_fixture.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"
#include "hefesto/tapeout/shuttle/package/views/assemble.hpp"
#include "hefesto/tapeout/shuttle/ports/sealring_adapter.hpp"
#include "hefesto/tapeout/shuttle/ports/shuttle_ports.hpp"
#include "hefesto/tapeout/shuttle/ports/signoff_adapter.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/source.hpp"
#include "hefesto/tapeout/signoff/profile/profile.hpp"

namespace shuttle = hefesto::tapeout::shuttle;
namespace so = hefesto::tapeout::signoff;
namespace sr_test = hefesto::tapeout::sealring::test;
namespace place = hefesto::tapeout::sealring::place;
namespace db = hefesto::db;
namespace fs = std::filesystem;

#define PRECHECK_TAGS "[cap:tapeout-shuttle-packages][req:Reproduced program prechecks]"
#define READINESS_TAGS "[cap:tapeout-shuttle-packages][req:Submission readiness summary]"
#define ASSEMBLY_TAGS "[cap:tapeout-shuttle-packages][req:Final layout assembly]"

namespace {

struct Scratch {
  fs::path root;
  Scratch() {
    std::random_device rd;
    root = fs::temp_directory_path() / ("hefesto-shuttle-adapters-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(root);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;
  ~Scratch() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

void write_bytes(const fs::path& path, const signoff_test::Bytes& bytes) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out.write(reinterpret_cast<const char*>(bytes.data()),  // NOLINT(*-reinterpret-cast)
            static_cast<std::streamsize>(bytes.size()));
}

shuttle::CheckItem check(std::string id, std::string name) {
  shuttle::CheckItem item;
  item.id = std::move(id);
  item.program_name = std::move(name);
  return item;
}

/// A sky130A program profile whose top is `top`, with a structural check,
/// a KLayout deck item, an external item and a check no evaluator knows.
shuttle::ProgramProfile small_profile() {
  shuttle::ProgramProfile p;
  p.id = "test-program";
  p.version = 3;
  p.pdk.family = "sky130";
  p.pdk.variants = {"sky130A"};
  p.top.kind = shuttle::TopRule::Kind::literal;
  p.top.literals = {"top"};
  shuttle::CheckItem deck = check("klayout-feol", "KLayout FEOL");
  deck.klayout = shuttle::KlayoutDeck{"sky130A_mr.drc", {{"feol", "true"}}};
  shuttle::CheckItem external = check("verilog-syntax-check", "Verilog syntax check");
  external.external = "https://example.invalid/precheck";
  p.checks = {check("topcell-check", "topcell_check"), check("cell-name-check", "Cell name check"), deck, external,
              check("program-only", "Program only")};
  return p;
}

const shuttle::SignoffItem& item(const shuttle::SignoffSummary& s, std::string_view id) {
  const auto it = std::find_if(s.items.begin(), s.items.end(), [id](const auto& i) { return i.id == id; });
  REQUIRE(it != s.items.end());
  return *it;
}

}  // namespace

TEST_CASE("program check ids run as checklist items", PRECHECK_TAGS) {
  // Q-TAPEOUT-330: a deck item runs as klayout:<id>, a checklist id is
  // kept, the table maps the program's structural ids, others keep theirs.
  CHECK(shuttle::checklist_item_id(check("magic-drc", "Magic DRC")) == "magic-drc");
  CHECK(shuttle::checklist_item_id(check("pin-check", "Pin check")) == "pins");
  CHECK(shuttle::checklist_item_id(check("check-size", "CheckSize")) == "boundary");
  CHECK(shuttle::checklist_item_id(check("topcell-check", "topcell_check")) == "top-cell");
  CHECK(shuttle::checklist_item_id(check("klayout-offgrid", "klayout_offgrid")) == "off-grid");
  shuttle::CheckItem deck = check("klayout-offgrid", "KLayout offgrid");
  deck.klayout = shuttle::KlayoutDeck{"sky130A_mr.drc", {}};
  CHECK(shuttle::checklist_item_id(deck) == "klayout:klayout-offgrid");
  CHECK(shuttle::checklist_item_id(check("oeb", "oeb")) == "oeb");
}

TEST_CASE("every built-in profile is a valid checklist profile", PRECHECK_TAGS) {
  const shuttle::BuiltinProfileSource source;
  for (const auto& ref : source.list()) {
    INFO(ref.id);
    auto loaded = source.load(ref.id);
    REQUIRE(loaded.ok());
    const so::ChecklistProfile checklist = shuttle::to_checklist_profile(loaded.value());
    CHECK(so::validate(checklist).ok());
    REQUIRE(checklist.checks.size() == loaded.value().checks.size());
    for (std::size_t i = 0; i < checklist.checks.size(); ++i) {
      CHECK(checklist.checks[i].program_name == loaded.value().checks[i].program_name);
    }
  }
}

TEST_CASE("the checklist adapter runs the checklist on the written GDS", PRECHECK_TAGS READINESS_TAGS) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const Scratch s;
    signoff_test::GdsBuilder b;
    b.begin("top").rect(68, 20, 0, 0, 1000, 1000).end();
    write_bytes(s.root / "pkg/gds/top.gds", b.finish());
    shuttle::ChecklistPortOptions options;
    options.magic_compat = compat;
    shuttle::ChecklistSignoffPort port{options};
    shuttle::SignoffRequest request{s.root / "pkg/gds/top.gds", "", "sky130A@0fe599b2", small_profile(),
                                    s.root / "proj/signoff"};
    const auto ran = port.run(request, shuttle::CancelToken{});
    REQUIRE(ran.ok());
    const shuttle::SignoffSummary& summary = ran.value();
    CHECK(summary.profile_id == "test-program");
    CHECK(summary.profile_version == 3);
    REQUIRE(summary.items.size() == 5);
    CHECK(summary.items[0].id == "topcell-check");  // the program's order and names
    CHECK(summary.items[0].program_name == "topcell_check");
    CHECK(item(summary, "topcell-check").result == shuttle::CheckResult::pass);
    CHECK(item(summary, "klayout-feol").result != shuttle::CheckResult::pass);  // no KLayout runner here
    CHECK(item(summary, "program-only").result == shuttle::CheckResult::not_run);
    CHECK_FALSE(summary.ready);
    // The run folder is under report_base, not in the package (Q-TAPEOUT-331).
    CHECK(summary.report_folder.parent_path() == s.root / "proj/signoff");
    CHECK(fs::is_directory(summary.report_folder));
    CHECK_FALSE(fs::exists(s.root / "pkg/signoff"));
  }
}

TEST_CASE("the checklist adapter reports a failing structural check", PRECHECK_TAGS) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const Scratch s;
    signoff_test::GdsBuilder b;
    b.begin("top").rect(68, 20, 0, 0, 1000, 1000).end();
    b.begin("other").rect(68, 20, 0, 0, 1000, 1000).end();  // two top cells
    write_bytes(s.root / "pkg/top.gds", b.finish());
    shuttle::ChecklistPortOptions options;
    options.magic_compat = compat;
    shuttle::ChecklistSignoffPort port{options};
    const auto ran = port.run(shuttle::SignoffRequest{s.root / "pkg/top.gds", "", "sky130A", small_profile(),
                                                      s.root / "signoff"},
                              shuttle::CancelToken{});
    REQUIRE(ran.ok());
    CHECK(item(ran.value(), "topcell-check").result == shuttle::CheckResult::fail);
    CHECK_FALSE(ran.value().ready);
  }
}

TEST_CASE("the checklist adapter passes the exported layout's fill status to the checklist", READINESS_TAGS) {
  const Scratch s;
  signoff_test::GdsBuilder b;
  b.begin("top_fill").rect(68, 28, 0, 0, 1000, 1000).end();
  b.begin("top").rect(68, 20, 5000, 0, 6000, 1000).sref("top_fill", 0, 0).end();
  write_bytes(s.root / "pkg/top.gds", b.finish());
  shuttle::ProgramProfile profile = small_profile();
  profile.requirements.fill = true;
  shuttle::CheckItem fill = profile.checks.front();
  fill.id = "fill";
  fill.program_name = "fill";
  profile.checks.push_back(fill);
  shuttle::SignoffRequest request{s.root / "pkg/top.gds", "", "sky130A", profile, s.root / "signoff"};
  shuttle::ChecklistSignoffPort port;
  const auto result = [&](shuttle::FillFreshness state) {
    request.fill = state;
    const auto ran = port.run(request, shuttle::CancelToken{});
    REQUIRE(ran.ok());
    return item(ran.value(), "fill").result;
  };
  CHECK(result(shuttle::FillFreshness::current) == shuttle::CheckResult::pass);
  CHECK(result(shuttle::FillFreshness::stale) == shuttle::CheckResult::fail);
  // Unknown freshness is a warning item, which a package summary counts as passed.
  CHECK(result(shuttle::FillFreshness::unknown) == shuttle::CheckResult::pass);
}

// Regression: with no report folder the adapter wrote its run under the
// fixed, shared /tmp/hefesto-shuttle-signoff; it now refuses the run.
TEST_CASE("the checklist adapter needs a report folder", PRECHECK_TAGS) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const Scratch s;
    signoff_test::GdsBuilder b;
    b.begin("top").rect(68, 20, 0, 0, 1000, 1000).end();
    write_bytes(s.root / "pkg/top.gds", b.finish());
    shuttle::ChecklistPortOptions options;
    options.magic_compat = compat;
    shuttle::ChecklistSignoffPort port{options};
    const auto ran = port.run(shuttle::SignoffRequest{s.root / "pkg/top.gds", "", "sky130A", small_profile(), {}},
                              shuttle::CancelToken{});
    REQUIRE_FALSE(ran.ok());
    CHECK(ran.error().code == "TAPEOUT-SHUTTLE-003");
  }
}

// Regression: the adapter ran the checklist on a fresh local file system,
// so a session whose files are sandboxed, redirected or in memory had its
// package read, and its report written, outside that file system.
TEST_CASE("the checklist adapter runs on the session's file system", PRECHECK_TAGS) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
    const hefesto::platform::PlatformServices view = services.view();
    signoff_test::GdsBuilder b;
    b.begin("top").rect(68, 20, 0, 0, 1000, 1000).end();
    const signoff_test::Bytes bytes = b.finish();
    const std::string gds(reinterpret_cast<const char*>(bytes.data()),  // NOLINT(*-reinterpret-cast)
                          bytes.size());
    const fs::path base = "/hefesto-memory-only/proj";
    REQUIRE(view.files.write_atomic(base / "pkg/gds/top.gds", gds).ok());
    shuttle::ChecklistPortOptions options;
    options.services = &view;
    options.magic_compat = compat;
    shuttle::ChecklistSignoffPort port{options};
    const auto ran = port.run(
        shuttle::SignoffRequest{base / "pkg/gds/top.gds", "", "sky130A", small_profile(), base / "signoff"},
        shuttle::CancelToken{});
    INFO((ran.ok() ? std::string{} : ran.error().code + ": " + ran.error().text));
    REQUIRE(ran.ok());
    CHECK(item(ran.value(), "topcell-check").result == shuttle::CheckResult::pass);
    CHECK(ran.value().report_folder.parent_path() == base / "signoff");
    CHECK(view.files.exists(ran.value().report_folder));
    CHECK_FALSE(fs::exists(base));  // nothing on the local disk
  }
}

TEST_CASE("a cancelled export cancels the checklist run", READINESS_TAGS) {
  const Scratch s;
  signoff_test::GdsBuilder b;
  b.begin("top").rect(68, 20, 0, 0, 1000, 1000).end();
  write_bytes(s.root / "pkg/top.gds", b.finish());
  shuttle::ChecklistSignoffPort port;
  const std::atomic<bool> cancelled{true};
  const auto ran = port.run(shuttle::SignoffRequest{s.root / "pkg/top.gds", "", "sky130A", small_profile(),
                                                    s.root / "signoff"},
                            shuttle::CancelToken{&cancelled});
  REQUIRE(ran.ok());
  CHECK_FALSE(ran.value().ready);
  CHECK(ran.value().reason.find("incomplete") != std::string::npos);
}

namespace {

/// A chip `chip` of w x h µm (FIXED_BBOX) in the seal-ring test session.
void make_chip(sr_test::Console& c, std::int64_t w_um, std::int64_t h_um) {
  const double per_lambda = place::nm_per_unit(c.editor) * static_cast<double>(c.editor.grid.internal) /
                            static_cast<double>(c.editor.grid.lambda);
  const auto units = [&](std::int64_t um) {
    return std::to_string(static_cast<std::int64_t>(static_cast<double>(um) * 1000.0 / per_lambda));
  };
  REQUIRE(c.run("load chip").ok());
  REQUIRE(c.run("property FIXED_BBOX \"0 0 " + units(w_um) + " " + units(h_um) + "\"").ok());
}

shuttle::ProgramProfile seal_profile() {
  shuttle::ProgramProfile p;
  p.id = "seal-program";
  p.version = 1;
  p.pdk.family = "sky130";
  p.pdk.variants = {"sky130A"};
  p.requirements.seal_ring = true;
  p.requirements.seal_ring_cell = {"advSeal_6um_gen*"};
  return p;
}

const db::CellUse* use_of(const db::CellDef& parent, std::string_view child) {
  for (const auto& use : parent.uses()) {
    if (use->def != nullptr && use->def->name() == child) {
      return use.get();
    }
  }
  return nullptr;
}

}  // namespace

TEST_CASE("Seal ring placed by the session port", ASSEMBLY_TAGS) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    sr_test::Console c;
    c.compat(compat);
    make_chip(c, 1000, 1000);
    hefesto::diag::CollectingSink sink;
    hefesto::cmd::CommandContext ctx(c.services.view(), c.project, c.script, sink, c.registry, &c.editor);
    auto port = std::make_shared<shuttle::SealRingSessionPort>(ctx, c.editor, "/rings");
    REQUIRE(port->available());
    shuttle::AssemblyRequest request;
    request.profile = seal_profile();
    request.top = "chip_top";
    request.design_cell = "chip";
    request.ports = shuttle::ShuttlePorts{nullptr, port, nullptr};
    auto assembled = shuttle::assemble_top(request, c.editor);
    INFO((assembled.ok() ? std::string{} : assembled.error().code + ": " + assembled.error().text));
    REQUIRE(assembled.ok());
    CHECK(assembled.value().scratch);
    const db::CellDef* top = c.editor.cells.find("chip_top");
    REQUIRE(top != nullptr);
    const db::CellUse* ring = use_of(*top, "advSeal_6um_gen");
    const db::CellUse* chip = use_of(*top, "chip");
    REQUIRE(ring != nullptr);
    REQUIRE(chip != nullptr);
    CHECK(ring->transform == db::kIdentity);  // the ring at the origin
    const auto units6 = static_cast<db::Coord>(6000.0 / place::nm_per_unit(c.editor));
    CHECK(chip->transform == db::translation(units6, units6));  // the chip at the sky130 inner offset
    CHECK(c.editor.cells.find("chip_top_sealed") == nullptr);  // the wrap's own cell is gone
    CHECK(c.editor.edit_cell != nullptr);
    CHECK(c.editor.edit_cell->name() == "chip");  // the previous edit cell again
    CHECK(c.editor.cells.find("chip")->uses().empty());  // the user's cell is unchanged
    shuttle::discard_assembly(assembled.value(), c.editor);
    CHECK(c.editor.cells.find("chip_top") == nullptr);
    // The rings went to the port's own run folder, removed with the port.
    const std::filesystem::path run = port->run_folder();
    CHECK(run.parent_path() == std::filesystem::path{"/rings"});
    CHECK(run.filename().string().rfind("run-", 0) == 0);
    CHECK(c.fs().exists(run / "chip_top"));
    request.ports = shuttle::ShuttlePorts{};
    port.reset();
    const auto left = c.fs().list("/rings");
    CHECK((!left.ok() || std::none_of(left.value().begin(), left.value().end(), [&c](const auto& p) {
             const auto below = c.fs().list(p);
             return !below.ok() || !below.value().empty();
           })));
  }
}

// Regression: every export of a top wrote its rings to the same fixed
// folder (a shared /tmp path); two ports now never share one.
TEST_CASE("Two seal-ring ports never share a ring folder", ASSEMBLY_TAGS) {
  std::vector<std::filesystem::path> folders;
  for (int run = 0; run < 2; ++run) {
    sr_test::Console c;
    make_chip(c, 1000, 1000);
    hefesto::diag::CollectingSink sink;
    hefesto::cmd::CommandContext ctx(c.services.view(), c.project, c.script, sink, c.registry, &c.editor);
    auto port = std::make_shared<shuttle::SealRingSessionPort>(ctx, c.editor, "/rings");
    shuttle::AssemblyRequest request;
    request.profile = seal_profile();
    request.top = "chip_top";
    request.design_cell = "chip";
    request.ports = shuttle::ShuttlePorts{nullptr, port, nullptr};
    auto assembled = shuttle::assemble_top(request, c.editor);
    INFO((assembled.ok() ? std::string{} : assembled.error().code + ": " + assembled.error().text));
    REQUIRE(assembled.ok());
    folders.push_back(port->run_folder());
    shuttle::discard_assembly(assembled.value(), c.editor);
  }
  REQUIRE(folders.size() == 2);
  CHECK_FALSE(folders[0].empty());
  CHECK(folders[0] != folders[1]);
}

TEST_CASE("an existing seal ring passes the step with an available port", ASSEMBLY_TAGS) {
  // Q-TAPEOUT-332: the layout's own ring is kept; no second ring is made.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    sr_test::Console c;
    c.compat(compat);
    make_chip(c, 1000, 1000);
    REQUIRE(c.run("sealring wrap").ok());  // chip_sealed holds advSeal_6um_gen
    hefesto::diag::CollectingSink sink;
    hefesto::cmd::CommandContext ctx(c.services.view(), c.project, c.script, sink, c.registry, &c.editor);
    auto port = std::make_shared<shuttle::SealRingSessionPort>(ctx, c.editor, "/rings");
    REQUIRE(port->available());
    shuttle::AssemblyRequest request;
    request.profile = seal_profile();
    request.top = "chip_top";
    request.design_cell = "chip_sealed";
    request.ports = shuttle::ShuttlePorts{nullptr, port, nullptr};
    auto assembled = shuttle::assemble_top(request, c.editor);
    REQUIRE(assembled.ok());
    CHECK_FALSE(assembled.value().scratch);  // nothing added: the design cell is written as is
    CHECK(assembled.value().assembled_top == "chip_sealed");
    CHECK(c.editor.cells.find("chip_top") == nullptr);
  }
}

TEST_CASE("a gf180mcu session's seal-ring port is available", ASSEMBLY_TAGS) {
  // Q-TAPEOUT-332: the port was unavailable for gf180mcu only until the native
  // generator landed (m13-tapeout-sealring task 7.1, round 3); it needs no PDK files.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    sr_test::Console c{"gf180mcuD", false};
    c.compat(compat);
    hefesto::diag::CollectingSink sink;
    hefesto::cmd::CommandContext ctx(c.services.view(), c.project, c.script, sink, c.registry, &c.editor);
    const shuttle::SealRingSessionPort port{ctx, c.editor, "/rings"};
    CHECK(port.available());
  }
}

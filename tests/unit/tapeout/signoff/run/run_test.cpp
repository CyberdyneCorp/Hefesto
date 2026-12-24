// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The default order, the stop rule, cancellation, progress, run_signoff
// with fake evaluators, `ready`, the run key and staleness (spec "Checklist
// model", "Default check order", "Sign-off input identity and freshness",
// "Sign-off run isolation and execution"; design D4, Q-TAPEOUT-53, -54,
// -55, -57).
//
// Owner: MODEL.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "hefesto/gds/stream/gzip.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "run_fixture.hpp"

using signoff_test::fixed_time;
using signoff_test::RunFixture;
namespace so = hefesto::tapeout::signoff;
namespace gds = hefesto::gds;
namespace diag = hefesto::diag;
namespace platform = hefesto::platform;

namespace {

constexpr const char* kModel = "[cap:tapeout-signoff-checklist][req:Checklist model]";
constexpr const char* kOrder = "[cap:tapeout-signoff-checklist][req:Default check order]";
constexpr const char* kIdentity = "[cap:tapeout-signoff-checklist][req:Sign-off input identity and freshness]";
constexpr const char* kIsolation = "[cap:tapeout-signoff-checklist][req:Sign-off run isolation and execution]";
constexpr const char* kDetails = "[cap:tapeout-signoff-checklist][req:Run folders and report details]";

std::vector<std::string> ids(const std::vector<so::ItemSpec>& specs) {
  std::vector<std::string> out;
  for (const auto& s : specs) {
    out.push_back(s.id);
  }
  return out;
}

so::ItemSpec spec(std::string id) {
  so::ItemSpec s;
  s.id = std::move(id);
  return s;
}

std::string gzip(const std::string& text) {
  auto inner = std::make_unique<gds::MemorySink>();
  gds::MemorySink* raw = inner.get();
  // make_gzip_sink owns the inner sink; keep a pointer to read it back.
  auto sink = gds::make_gzip_sink(std::move(inner), 6);
  REQUIRE(sink.ok());
  std::vector<std::byte> bytes(text.size());
  std::transform(text.begin(), text.end(), bytes.begin(), [](char c) { return static_cast<std::byte>(c); });
  REQUIRE(sink.value()->write(bytes).ok());
  REQUIRE(sink.value()->finish().ok());
  std::string out(raw->bytes().size(), '\0');
  std::transform(raw->bytes().begin(), raw->bytes().end(), out.begin(), [](std::byte b) { return static_cast<char>(b); });
  return out;
}

so::RunResult ready_run() {
  so::RunResult run;
  run.run_id = "20261202T102030Z-aaaaaaaaaaaa";
  run.key = so::RunKey{"h1", std::nullopt, so::PdkPin{"sky130", "sky130A", "p1"}, so::ProfileRef{"generic-sky130", 1}};
  run.state = so::RunState::complete;
  run.hefesto_version = "0.0.1";
  for (const auto& s : so::default_checks()) {
    so::ItemResult item;
    item.id = s.id;
    item.title = s.title;
    item.severity = s.severity;
    item.result = so::Result::pass;
    run.items.push_back(item);
  }
  return run;
}

so::ItemResult& item_of(so::RunResult& run, std::string_view id) {
  return *std::find_if(run.items.begin(), run.items.end(), [id](const so::ItemResult& i) { return i.id == id; });
}

}  // namespace

TEST_CASE("the default order has the spec's items and stable ids", kOrder) {
  const std::vector<std::string> expected = {"top-cell",  "top-name", "units-origin", "boundary", "cell-names",
                                             "layers",    "zero-area", "off-grid",    "seal-ring", "fill",
                                             "density",   "pins",      "power-pins",  "magic-drc", "antenna",
                                             "lvs"};
  CHECK(ids(so::default_checks()) == expected);
  const auto emir = so::default_item("em-ir");
  REQUIRE(emir.has_value());
  CHECK(emir->position == 17);
  CHECK_FALSE(emir->in_default_order);
  const auto deck = so::default_item("klayout:sky130-feol");
  REQUIRE(deck.has_value());
  CHECK(deck->position == 14);
  CHECK(so::item_kind("klayout:sky130-feol") == "klayout");
  CHECK(so::item_kind("magic-drc") == "magic-drc");
  for (const auto& item : so::default_items()) {
    CHECK(item.optional == (item.position > 8));
  }
}

TEST_CASE("a profile reorders, adds and drops optional items; required items stay", kOrder) {
  so::ChecklistProfile profile;
  profile.checks = {spec("top-cell"), spec("boundary"), spec("magic-drc"), spec("klayout:x")};
  // top-name, units-origin, cell-names, layers, zero-area and off-grid are
  // required: each is inserted before the first later default item.
  CHECK(ids(so::run_order(profile)) ==
        std::vector<std::string>{"top-cell", "top-name", "units-origin", "boundary", "cell-names", "layers",
                                 "zero-area", "off-grid", "magic-drc", "klayout:x"});
  CHECK(so::run_order(profile)[9].title == "klayout:x");  // an unknown title is the id
  // A reordered profile keeps its order; the missing required items go first.
  profile.checks = {spec("magic-drc"), spec("klayout:x"), spec("top-cell")};
  const auto reordered = ids(so::run_order(profile));
  CHECK(reordered.size() == 10);
  CHECK(reordered[7] == "magic-drc");
  CHECK(reordered[8] == "klayout:x");
  CHECK(reordered[9] == "top-cell");
  CHECK(so::is_stop_item("top-cell"));
  CHECK(so::is_stop_item("units-origin"));
  CHECK_FALSE(so::is_stop_item("boundary"));
}

TEST_CASE("Continue after DRC failure", kOrder) {
  RunFixture f;
  f.evaluators({{"magic-drc", so::Result::fail}, {"density", so::Result::fail}});
  const auto run = so::run_signoff(f.request, f.context);
  REQUIRE(run.ok());
  CHECK(run.value().state == so::RunState::complete);
  CHECK(f.item(run.value(), "magic-drc").result == so::Result::fail);
  CHECK(f.item(run.value(), "density").result == so::Result::fail);
  CHECK(f.item(run.value(), "antenna").result == so::Result::pass);  // the run went on
  CHECK(f.evaluated.size() == so::default_checks().size());
  const auto ready = so::evaluate_ready(run.value(), f.request.profile, so::WaiverEvaluation{});
  CHECK_FALSE(ready.ready);
  CHECK(ready.blocking == std::vector<std::string>{"density", "magic-drc"});
}

TEST_CASE("Stop on missing top cell", kOrder) {
  RunFixture f;
  f.evaluators();
  f.context.evaluators["top-cell"] = [&f](so::ItemContext&) {
    f.evaluated.push_back("top-cell");
    so::ItemOutcome outcome;
    outcome.result = so::Result::fail;
    outcome.messages.push_back(so::Message{"TAPEOUT-SIGNOFF-100", "2 top cells: a, b", std::nullopt});
    return outcome;
  };
  const auto run = so::run_signoff(f.request, f.context);
  REQUIRE(run.ok());
  CHECK(f.evaluated == std::vector<std::string>{"top-cell"});
  CHECK(f.item(run.value(), "top-cell").messages.front().text == "2 top cells: a, b");
  for (std::size_t i = 1; i < run.value().items.size(); ++i) {
    const auto& item = run.value().items[i];
    INFO(item.id);
    CHECK(item.result == so::Result::not_run);
    REQUIRE(item.messages.size() == 1);
    CHECK(item.messages[0].code == "TAPEOUT-SIGNOFF-010");
    CHECK(item.messages[0].text == "not run: top-cell failed");
  }
  CHECK(run.value().state == so::RunState::complete);
}

TEST_CASE("a warning failure of a stop item does not stop the run", kOrder) {
  RunFixture f;
  f.evaluators({{"top-name", so::Result::fail}});
  f.request.profile.checks = so::default_checks();
  f.request.profile.checks[1].severity = so::Severity::warning;
  const auto run = so::run_signoff(f.request, f.context);
  REQUIRE(run.ok());
  CHECK(f.evaluated.size() == so::default_checks().size());
}

TEST_CASE("cancelling between items leaves the run incomplete", kIsolation) {
  RunFixture f;
  f.evaluators();
  f.context.evaluators["units-origin"] = [&f](so::ItemContext& item) {
    f.evaluated.push_back(item.spec.id);
    item.context.cancel = true;  // the user presses Cancel while item 3 runs
    so::ItemOutcome outcome;
    outcome.result = so::Result::pass;
    return outcome;
  };
  const auto run = so::run_signoff(f.request, f.context);
  REQUIRE(run.ok());
  CHECK(run.value().state == so::RunState::incomplete);
  CHECK(run.value().incomplete_reason == "cancelled");
  CHECK(f.evaluated == std::vector<std::string>{"top-cell", "top-name", "units-origin"});
  for (std::size_t i = 3; i < run.value().items.size(); ++i) {
    CHECK(run.value().items[i].result == so::Result::not_run);
    CHECK(run.value().items[i].messages.front().code == "TAPEOUT-SIGNOFF-011");
  }
  // The folder keeps the incomplete run; latest.json never names it.
  const auto results = so::load_results_json(f.files, f.request.out_base / run.value().run_id / "results.json");
  REQUIRE(results.ok());
  CHECK(results.value().run.state == so::RunState::incomplete);
  CHECK_FALSE(results.value().ready);
  CHECK_FALSE(f.files.exists(f.request.out_base / "latest.json"));
}

TEST_CASE("results are on disk after every item, as an interrupted run", kIsolation) {
  RunFixture f;
  f.evaluators();
  std::vector<std::string> seen;
  f.context.evaluators["boundary"] = [&f, &seen](so::ItemContext& item) {
    const auto on_disk = so::load_results_json(f.files, f.request.out_base / item.run.run_id / "results.json");
    REQUIRE(on_disk.ok());
    CHECK(on_disk.value().run.state == so::RunState::incomplete);
    CHECK(on_disk.value().run.incomplete_reason == "interrupted");
    for (const auto& i : on_disk.value().run.items) {
      seen.push_back(std::string{so::to_string(i.result)});
    }
    return so::ItemOutcome{so::Result::pass, {}, {}, 0, {}, {}, {}};
  };
  const auto run = so::run_signoff(f.request, f.context);
  REQUIRE(run.ok());
  REQUIRE(seen.size() == run.value().items.size());
  CHECK(seen[2] == "pass");     // units-origin was written before boundary ran
  CHECK(seen[3] == "not-run");  // boundary itself not yet
  const auto latest = so::read_latest(f.files, f.request.out_base);
  REQUIRE(latest.ok());
  REQUIRE(latest.value().has_value());
  CHECK(latest.value()->run_id == run.value().run_id);
}

TEST_CASE("progress is reported per item and an item with no evaluator is not-run", kModel) {
  RunFixture f;
  std::vector<std::size_t> indices;
  std::size_t count = 0;
  f.context.progress = [&](const so::ItemSpec&, std::size_t k, std::size_t n) {
    indices.push_back(k);
    count = n;
  };
  const auto run = so::run_signoff(f.request, f.context);  // no evaluators at all
  REQUIRE(run.ok());
  CHECK(count == so::default_checks().size());
  CHECK(indices.front() == 1);
  CHECK(indices.back() == count);
  for (const auto& item : run.value().items) {
    CHECK(item.result == so::Result::not_run);
    CHECK(item.messages.front().code == "TAPEOUT-SIGNOFF-012");
  }
  CHECK(run.value().hefesto_version == "0.0.1");
  CHECK(run.value().input_name == "top.gds");
  CHECK(run.value().run_id == "20261202T102030Z-" + run.value().key.input_sha256.substr(0, 12));
  CHECK_FALSE(so::evaluate_ready(run.value(), f.request.profile, so::WaiverEvaluation{}).ready);
}

TEST_CASE("an unreadable input fails before any run folder exists", kIdentity) {
  RunFixture f;
  f.request.input = "/proj/missing.gds";
  const auto run = so::run_signoff(f.request, f.context);
  REQUIRE_FALSE(run.ok());
  CHECK(run.error().code == "TAPEOUT-SIGNOFF-013");
  CHECK_FALSE(f.files.exists(f.request.out_base));
}

TEST_CASE("Compressed input", kIdentity) {
  RunFixture f;
  const std::string plain = "the GDS stream of top";
  REQUIRE(f.files.write_atomic("/proj/top.gds", plain).ok());
  REQUIRE(f.files.write_atomic("/proj/top.gds.gz", gzip(plain)).ok());
  const auto a = so::compute_input_identity(f.files, "/proj/top.gds");
  const auto b = so::compute_input_identity(f.files, "/proj/top.gds.gz");
  REQUIRE(a.ok());
  REQUIRE(b.ok());
  CHECK(a.value().sha256 != b.value().sha256);
  CHECK_FALSE(a.value().decompressed_sha256.has_value());
  REQUIRE(b.value().decompressed_sha256.has_value());
  CHECK(*b.value().decompressed_sha256 == a.value().sha256);
  const so::RunKey ka = so::make_run_key(a.value(), f.request);
  const so::RunKey kb = so::make_run_key(b.value(), f.request);
  CHECK(so::layout_sha256(ka) == so::layout_sha256(kb));
  CHECK(ka != kb);
  // SHA-256 of the bytes as submitted.
  REQUIRE(f.files.write_atomic("/proj/abc", "abc").ok());
  CHECK(so::compute_input_identity(f.files, "/proj/abc").value().sha256 ==
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST_CASE("the input identity of a file larger than one read chunk is its whole SHA-256 and size", kIdentity) {
  RunFixture f;
  std::string big((std::size_t{9} << 20) + 77, '\0');
  for (std::size_t i = 0; i < big.size(); ++i) {
    big[i] = static_cast<char>((i * 2654435761U) >> 13U);
  }
  REQUIRE(f.files.write_atomic("/proj/big.gds", big).ok());
  hefesto::pdk::Sha256 whole;
  whole.update(big);
  const auto identity = so::compute_input_identity(f.files, "/proj/big.gds");
  REQUIRE(identity.ok());
  CHECK(identity.value().sha256 == whole.finish_hex());
  CHECK(identity.value().size == big.size());
  CHECK_FALSE(identity.value().decompressed_sha256.has_value());
}

TEST_CASE("a corrupt gzip input is refused before the run", kIdentity) {
  RunFixture f;
  std::string bad = gzip("some layout bytes");
  bad.resize(bad.size() / 2);
  REQUIRE(f.files.write_atomic("/proj/top.gds", bad).ok());
  const auto run = so::run_signoff(f.request, f.context);
  REQUIRE_FALSE(run.ok());
  CHECK(run.error().code == "TAPEOUT-SIGNOFF-014");
}

TEST_CASE("Edit invalidates sign-off", kModel) {
  const so::RunResult run = ready_run();
  const so::ChecklistProfile profile;
  REQUIRE(so::evaluate_ready(run, profile, so::WaiverEvaluation{}).ready);
  so::CurrentInputs current{run.key, {}};
  current.key.input_sha256 = "h2";  // re-exported after an edit
  const auto stale = so::staleness(run, current);
  REQUIRE(stale.size() == run.items.size());
  CHECK(std::all_of(stale.begin(), stale.end(), [](so::Staleness s) { return s == so::Staleness::stale_run_key; }));
  CHECK_FALSE(so::evaluate_ready(run, profile, so::WaiverEvaluation{}, stale).ready);
  // The PDK pin and the profile version are part of the run key too.
  so::CurrentInputs pdk{run.key, {}};
  pdk.key.pdk.version_hash = "p2";
  CHECK(so::staleness(run, pdk).front() == so::Staleness::stale_run_key);
  so::CurrentInputs version{run.key, {}};
  version.key.profile.version = 2;
  CHECK(so::staleness(run, version).back() == so::Staleness::stale_run_key);
}

TEST_CASE("New reference netlist", kIdentity) {
  so::RunResult run = ready_run();
  item_of(run, "lvs").fingerprint.set("file:netlist", "n1");
  const so::ChecklistProfile profile;
  REQUIRE(so::evaluate_ready(run, profile, so::WaiverEvaluation{}).ready);
  so::CurrentInputs current{run.key, {}};
  so::Fingerprint changed;
  changed.set("file:netlist", "n2");
  current.fingerprints["lvs"] = changed;
  so::Fingerprint same;  // magic-drc read nothing extra: unchanged
  current.fingerprints["magic-drc"] = same;
  const auto stale = so::staleness(run, current);
  for (std::size_t i = 0; i < run.items.size(); ++i) {
    INFO(run.items[i].id);
    CHECK(stale[i] == (run.items[i].id == "lvs" ? so::Staleness::stale_fingerprint : so::Staleness::fresh));
  }
  const auto ready = so::evaluate_ready(run, profile, so::WaiverEvaluation{}, stale);
  CHECK_FALSE(ready.ready);
  CHECK(ready.blocking == std::vector<std::string>{"lvs"});
}

TEST_CASE("a different Hefesto version is shown but not stale; a layout edit without export is not stale",
          kIdentity) {
  const so::RunResult run = ready_run();
  const so::CurrentInputs current{run.key, {}};  // same file, PDK pin and profile
  const auto stale = so::staleness(run, current);
  CHECK(std::all_of(stale.begin(), stale.end(), [](so::Staleness s) { return s == so::Staleness::fresh; }));
  CHECK(so::other_hefesto_version(run, "0.0.2"));
  CHECK_FALSE(so::other_hefesto_version(run, "0.0.1"));
  CHECK(so::evaluate_ready(run, so::ChecklistProfile{}, so::WaiverEvaluation{}, stale).ready);
}

TEST_CASE("a waiver change re-evaluates ready without re-running", kModel) {
  so::RunResult run = ready_run();
  item_of(run, "magic-drc").result = so::Result::fail;
  so::ChecklistProfile profile;
  profile.checks = so::default_checks();
  so::WaiverEvaluation waivers;
  CHECK_FALSE(so::evaluate_ready(run, profile, waivers).ready);
  waivers.covered = {"magic-drc"};
  CHECK(so::evaluate_ready(run, profile, waivers).ready);
  // An item the program's precheck enforces never counts as waived.
  std::find_if(profile.checks.begin(), profile.checks.end(), [](const so::ItemSpec& s) {
    return s.id == "magic-drc";
  })->waivable = false;
  CHECK_FALSE(so::evaluate_ready(run, profile, waivers).ready);
}

TEST_CASE("deck items not run or external, and incomplete runs, are never ready", kModel) {
  so::RunResult run = ready_run();
  so::ItemResult deck;
  deck.id = "klayout:gf180mcu-drc";
  deck.severity = so::Severity::blocking;
  deck.result = so::Result::not_run;
  run.items.push_back(deck);
  CHECK(so::evaluate_ready(run, so::ChecklistProfile{}, so::WaiverEvaluation{}).blocking ==
        std::vector<std::string>{"klayout:gf180mcu-drc"});
  run.items.back().result = so::Result::external;
  CHECK_FALSE(so::evaluate_ready(run, so::ChecklistProfile{}, so::WaiverEvaluation{}).ready);
  run.items.back().result = so::Result::pass;
  CHECK(so::evaluate_ready(run, so::ChecklistProfile{}, so::WaiverEvaluation{}).ready);
  // A warning item that fails does not block; not-applicable does not block.
  item_of(run, "antenna").severity = so::Severity::warning;
  item_of(run, "antenna").result = so::Result::fail;
  item_of(run, "pins").result = so::Result::not_applicable;
  CHECK(so::evaluate_ready(run, so::ChecklistProfile{}, so::WaiverEvaluation{}).ready);
  run.state = so::RunState::incomplete;
  CHECK_FALSE(so::evaluate_ready(run, so::ChecklistProfile{}, so::WaiverEvaluation{}).ready);
}

TEST_CASE("Not-applicable blocking item", kModel) {
  // Q-TAPEOUT-80: not-applicable satisfies a blocking item.
  so::RunResult run = ready_run();
  REQUIRE(item_of(run, "pins").severity == so::Severity::blocking);
  item_of(run, "pins").result = so::Result::not_applicable;
  CHECK(so::evaluate_ready(run, so::ChecklistProfile{}, so::WaiverEvaluation{}).ready);
}

TEST_CASE("Warning on a blocking item", kModel) {
  // Q-TAPEOUT-81: a blocking item whose result is warning blocks ready.
  so::RunResult run = ready_run();
  REQUIRE(item_of(run, "fill").severity == so::Severity::blocking);
  item_of(run, "fill").result = so::Result::warning;
  const auto ready = so::evaluate_ready(run, so::ChecklistProfile{}, so::WaiverEvaluation{});
  CHECK_FALSE(ready.ready);
  CHECK(ready.blocking == std::vector<std::string>{"fill"});
}

TEST_CASE("Required item missing from a profile", kOrder) {
  // Q-TAPEOUT-82: a missing non-optional item is inserted back, not refused.
  so::ChecklistProfile profile;
  profile.checks = {spec("top-cell"), spec("boundary"), spec("magic-drc"), spec("klayout:x")};
  CHECK(ids(so::run_order(profile)) ==
        std::vector<std::string>{"top-cell", "top-name", "units-origin", "boundary", "cell-names", "layers",
                                 "zero-area", "off-grid", "magic-drc", "klayout:x"});
}

TEST_CASE("Fingerprint keeps its entries sorted and unique", kIdentity) {
  so::Fingerprint fp;
  fp.set("rd:feol", "true");
  fp.set("deck", "a.drc");
  fp.set("klayout", "KLayout 0.30.0");
  fp.set("deck", "b.drc");
  REQUIRE(fp.entries.size() == 3);
  CHECK(fp.entries[0].first == "deck");
  CHECK(fp.entries[0].second == "b.drc");
  CHECK(fp.entries[2].first == "rd:feol");
  CHECK(fp.get("klayout") == "KLayout 0.30.0");
  CHECK_FALSE(fp.get("file:lef").has_value());
}

namespace {

/// A file system whose writes of files ending in `fail_suffix` fail once
/// armed (a full disk or a read-only signoff/ folder).
class FailingWrites final : public platform::FileSystem {
 public:
  platform::MemoryFileSystem inner;
  std::string fail_suffix;
  bool armed = false;

  diag::Outcome<std::string> read(const platform::Path& p) override { return inner.read(p); }
  diag::Status write_atomic(const platform::Path& p, std::string_view d) override {
    if (armed && p.generic_string().ends_with(fail_suffix)) {
      return diag::make("PLATFORM-IO-002", "No space left on device");
    }
    return inner.write_atomic(p, d);
  }
  diag::Status append(const platform::Path& p, std::string_view d) override { return inner.append(p, d); }
  bool exists(const platform::Path& p) override { return inner.exists(p); }
  diag::Outcome<std::uint64_t> size(const platform::Path& p) override { return inner.size(p); }
  diag::Outcome<std::vector<platform::Path>> list(const platform::Path& d) override { return inner.list(d); }
  diag::Status create_directories(const platform::Path& d) override { return inner.create_directories(d); }
  diag::Status rename(const platform::Path& from, const platform::Path& to) override { return inner.rename(from, to); }
  diag::Status remove(const platform::Path& p) override { return inner.remove(p); }
};

/// A run on `files` whose items all pass; the last one arms the failure.
so::RunResult run_with_failing_writes(FailingWrites& files) {
  platform::FixedClock clock{fixed_time()};
  so::RunContext context{files, clock};
  so::RunRequest request;
  request.input = "/proj/top.gds";
  request.out_base = "/proj/signoff";
  request.profile.id = "test";
  request.profile.version = 1;
  request.pdk = so::PdkPin{"sky130", "sky130A", "0fe599b2"};
  REQUIRE(files.inner.create_directories("/proj").ok());
  REQUIRE(files.inner.write_atomic("/proj/top.gds", "GDS bytes").ok());
  const auto order = so::default_checks();
  for (const auto& spec : order) {
    const bool last = spec.id == order.back().id;
    context.evaluators[std::string{so::item_kind(spec.id)}] = [&files, last](so::ItemContext&) {
      files.armed = files.armed || last;
      return so::ItemOutcome{so::Result::pass, {}, {}, 0, {}, {}, {}};
    };
  }
  auto run = so::run_signoff(request, context);
  REQUIRE(run.ok());
  return std::move(run).value();
}

}  // namespace

TEST_CASE("Final reports cannot be written", kDetails) {
  // Regression: write_reports and write_latest failures were discarded, so
  // a run with no report on disk returned `complete` and could read ready.
  SECTION("results files") {
    FailingWrites files;
    files.fail_suffix = ".tmp";
    const so::RunResult run = run_with_failing_writes(files);
    CHECK(run.state == so::RunState::incomplete);
    CHECK(run.incomplete_reason == "write-failed");
    CHECK_FALSE(so::evaluate_ready(run, so::ChecklistProfile{}, so::WaiverEvaluation{}, {}).ready);
    CHECK_FALSE(files.inner.exists("/proj/signoff/latest.json"));
  }
  SECTION("latest.json") {
    FailingWrites files;
    files.fail_suffix = "latest.json.tmp";
    const so::RunResult run = run_with_failing_writes(files);
    CHECK(run.state == so::RunState::incomplete);
    CHECK(run.incomplete_reason == "write-failed");
    CHECK_FALSE(files.inner.exists("/proj/signoff/latest.json"));
    // The folder's results say so too, not `complete`.
    const auto on_disk = so::load_results_json(files.inner, "/proj/signoff/" + run.run_id + "/results.json");
    REQUIRE(on_disk.ok());
    CHECK(on_disk.value().run.state == so::RunState::incomplete);
    CHECK(on_disk.value().run.incomplete_reason == "write-failed");
  }
}

TEST_CASE("result, severity and category names round-trip", kModel) {
  for (const auto r : {so::Result::pass, so::Result::fail, so::Result::warning, so::Result::waived,
                       so::Result::not_applicable, so::Result::not_run, so::Result::external}) {
    CHECK(so::parse_result(so::to_string(r)) == r);
  }
  CHECK(so::to_string(so::Result::not_applicable) == "not-applicable");
  CHECK(so::to_string(so::Result::not_run) == "not-run");
  CHECK(so::parse_severity("blocking") == so::Severity::blocking);
  CHECK(so::parse_category("manufacturing") == so::Category::manufacturing);
  CHECK_FALSE(so::parse_result("passed").has_value());
  CHECK(so::parse_run_state("incomplete") == so::RunState::incomplete);
}

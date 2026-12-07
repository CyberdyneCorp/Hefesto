// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M7 round 6 (tasks.md 16.1, design D19): `extract` and `extract all` run
// through the desktop's progress host (MaskSession::write_host) when one is
// set, so the top bar's Extract button gets the M5 running header,
// Interrupt card and cancel. Without a host (CLI, tests) they run inline.
// Owner: SHELL (the host route); EXTCMD (the command).

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/mask/gen/progress.hpp"
#include "hefesto/ui/diag_codes.hpp"
#include "hefesto/ui/state.hpp"
#include "run_fixture.hpp"

using extcmd_test::mag;
using extcmd_test::Session;

namespace {

const std::string kLeaf = mag("<< metal1 >>\nrect 0 0 10 4\n<< labels >>\nrlabel metal1 2 2 2 2 0 a\n");

/// A host that records its labels and runs the work with `progress`.
struct RecordingHost {
  std::vector<std::string> labels;
  std::atomic<bool> cancel{false};
  hefesto::mask::Progress progress;

  void install(Session& s) {
    progress.cancel = &cancel;
    s.editor.mask.write_host = [this](std::string_view label, const hefesto::mask::ProgressWork& work) {
      labels.emplace_back(label);
      return work(&progress);
    };
  }
};

}  // namespace

TEST_CASE("extract all runs through the desktop's progress host",
          "[cap:extract-commands][req:Extract all, cell, parents and showparents]") {
  Session s;
  s.load("leaf", kLeaf);
  RecordingHost host;
  host.install(s);
  REQUIRE(s.run("extract all").ok());
  CHECK(host.labels == std::vector<std::string>{"leaf.ext"});
  CHECK(s.exists("leaf.ext"));
  CHECK(s.take_printed().find("Extracting leaf into /w/leaf.ext:") != std::string::npos);
}

TEST_CASE("an Interrupt from the host keeps the previous .ext",
          "[cap:extract-commands][req:Incremental extraction]") {
  Session s;
  s.load("leaf", kLeaf);
  s.file("leaf.ext", "timestamp 1\nprevious\n");
  RecordingHost host;
  host.install(s);
  host.cancel = true;  // the card's Interrupt before the first cell
  REQUIRE(s.run("extract all").ok());
  CHECK(host.labels == std::vector<std::string>{"leaf.ext"});
  CHECK(s.read("leaf.ext") == "timestamp 1\nprevious\n");
  CHECK_FALSE(s.exists(".leaf.ext.hefesto-tmp"));
  s.editor.mask.write_host = {};  // no host: inline, as the CLI
  REQUIRE(s.run("extract all").ok());
  CHECK(s.read("leaf.ext").rfind("timestamp 100", 0) == 0);
}

TEST_CASE("an Interrupt taken at a tick inside the cell's passes keeps the previous .ext",
          "[cap:extract-commands][req:Progress and summary messages]") {
  // M7 round 8 (task 16.1, decision M7-R8-1): the extraction ticks the host's
  // Progress while it runs, so the desktop draws frames and takes Ctrl-C or the
  // Interrupt card inside a cell, not only after the cell is committed.
  Session s;
  s.load("leaf", kLeaf);
  s.file("leaf.ext", "timestamp 1\nprevious\n");
  RecordingHost host;
  host.install(s);
  int ticks = 0;
  host.progress.tick = [&] {
    if (++ticks == 2) {
      host.cancel = true;  // the first tick is the run's, before the cell
    }
  };
  REQUIRE(s.run("extract all").ok());
  CHECK(ticks >= 2);
  CHECK(s.read("leaf.ext") == "timestamp 1\nprevious\n");
  CHECK_FALSE(s.exists(".leaf.ext.hefesto-tmp"));
}

TEST_CASE("without a host, the session's interrupt stops extract all and keeps the previous .ext",
          "[cap:extract-commands][req:Incremental extraction]") {
  // Regression (m11-agent-mcp-server D20 cancel-extract): the inline run had
  // no Progress, so neither Ctrl-C nor an MCP cancel (both raise
  // interrupt_pending) stopped it; it ran to the end and wrote the .ext.
  Session s;
  s.load("leaf", kLeaf);
  s.file("leaf.ext", "timestamp 1\nprevious\n");
  hefesto::ui::state(s.editor).interrupt_pending = true;
  const auto interrupted = s.run("extract all");
  CHECK_FALSE(hefesto::ui::state(s.editor).interrupt_pending);  // the dispatcher took it
  bool reported = false;
  for (const auto& d : interrupted.diagnostics) {
    reported = reported || d.code == hefesto::ui::codes::kInterrupted;
  }
  CHECK(reported);
  CHECK(s.read("leaf.ext") == "timestamp 1\nprevious\n");
  CHECK_FALSE(s.exists(".leaf.ext.hefesto-tmp"));
  REQUIRE(s.run("extract all").ok());
  CHECK(s.read("leaf.ext").rfind("timestamp 100", 0) == 0);
}

TEST_CASE("a run cancelled at any tick leaves nothing behind for the next run",
          "[cap:extract-commands][req:Progress and summary messages]") {
  // Regression (m11-agent-mcp-server D20 cancel-extract): the cancelled
  // pass's data is freed off the call's path (a detached thread) instead
  // of before the command returns; the next run must still see clear client
  // slots and write the same .ext as a run that was never cancelled.
  const std::string grid = mag("<< metal1 >>\nrect 0 0 4 4\nrect 8 0 12 4\nrect 0 8 4 12\nrect 8 8 12 12\n");
  Session clean;
  clean.load("leaf", grid);
  REQUIRE(clean.run("extract all").ok());
  const std::string expected = clean.read("leaf.ext");
  for (int at = 2; at <= 8; ++at) {
    INFO("cancelled at tick " << at);
    Session s;
    s.load("leaf", grid);
    RecordingHost host;
    host.install(s);
    int ticks = 0;
    host.progress.tick = [&] {
      if (++ticks == at) {
        host.cancel = true;
      }
    };
    REQUIRE(s.run("extract all").ok());
    host.cancel = false;
    host.progress.tick = {};
    REQUIRE(s.run("extract all").ok());
    CHECK(s.read("leaf.ext") == expected);
  }
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for crafted `block` and `flow` command lines through the
// command registry (capabilities digital-flow-block-import "Block
// commands", digital-flow-mixed-signal, digital-flow-run "Flow commands",
// digital-flow-results; openspec/changes/m10-digital-flow design D17,
// tasks.md 14.3). The first byte selects the mode: bit 0 set runs with
// magic-compat OFF; bit 1 set lets the recording host "start" a process
// that has already ended with status 0 (else every start is refused with
// DIGITAL-RUN-002). Every other line of the input is one command line, run
// only when its first word is `block` or `flow`, at most kMaxLines of them,
// each at most kMaxLineLength bytes, without Tcl substitution characters
// and with no number of more than kMaxDigits digits.
//
// The session runs over an in-memory file system holding a project `/p`
// (a `blocks/` folder indexed as the block store's, and a run's `final/`
// folder `/p/src/final` with a hand-made LEF and Verilog netlist to import),
// a small technology, and an editable cell `top`. Process starts go to the
// recording FlowProcessHost installed in the flow runtime, so no process is
// ever started and nothing is written outside memory. The commands must
// not crash, hang or leak.
//
// Owner: CORE (m10-digital-flow round 3).

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/run/host.hpp"
#include "hefesto/digital/run/session.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace {

namespace run = hefesto::digital::run;

constexpr std::size_t kMaxLines = 16;
constexpr std::size_t kMaxLineLength = 256;
constexpr std::size_t kMaxDigits = 6;
constexpr std::array<std::string_view, 2> kCommands = {"block", "flow"};

constexpr std::string_view kTech = R"(tech
    format 35
    fuzzdigital
end
planes
    metal1,m1
    metal2,m2
end
types
    metal1    metal1,m1
    metal2    metal2,m2
end
contact
end
styles
    styletype mos
end
compose
end
connect
end
cifoutput
style gds
    scalefactor 5 nanometers
    gridlimit 5
    layer M1 metal1
        calma 68 20
    layer M2 metal2
        calma 69 20
end
cifinput
style gds
    scalefactor 5 nanometers
    layer metal1 M1
        calma 68 20
    layer metal2 M2
        calma 69 20
end
drc
end
lef
    routing metal1 met1
    routing metal2 met2
end
extract
end
)";

constexpr std::string_view kLef = R"(VERSION 5.7 ;
BUSBITCHARS "[]" ;
UNITS
  DATABASE MICRONS 1000 ;
END UNITS
MACRO spm
  CLASS BLOCK ;
  ORIGIN 0 0 ;
  SIZE 10 BY 8 ;
  PIN VPWR
    DIRECTION INOUT ;
    USE POWER ;
    PORT
      LAYER met1 ;
        RECT 0 7 1 8 ;
    END
  END VPWR
  PIN VGND
    DIRECTION INOUT ;
    USE GROUND ;
    PORT
      LAYER met1 ;
        RECT 0 0 1 1 ;
    END
  END VGND
  PIN a
    DIRECTION INPUT ;
    USE SIGNAL ;
    PORT
      LAYER met2 ;
        RECT 0 3 1 4 ;
    END
  END a
END spm
END LIBRARY
)";

constexpr std::string_view kNetlist = "module spm (VPWR, VGND, a);\n  inout VPWR;\n  inout VGND;\n  input a;\nendmodule\n";

/// Records every launch and never starts a process.
class RecordingHost final : public run::FlowProcessHost {
 public:
  bool started_ended = false;  // mode bit 1: a start "succeeds" with a process that has ended
  std::vector<run::FlowLaunch> launches;

  [[nodiscard]] bool supported() const noexcept override { return true; }
  [[nodiscard]] bool elevated() const noexcept override { return false; }
  [[nodiscard]] run::Environment own_environment() const override { return {{"PATH", "/usr/bin:/bin"}}; }
  [[nodiscard]] hefesto::diag::Outcome<run::ProcessHandle> start(const run::FlowLaunch& launch) override {
    if (launches.size() < kMaxLines) {
      launches.push_back(launch);
    }
    if (!started_ended) {
      return hefesto::diag::make(hefesto::digital::codes::kInstallUnusable, "the fuzzing host starts no process");
    }
    run::ProcessHandle handle;
    handle.record.pid = 1;
    handle.record.pgid = 1;
    handle.record.start_time = "0";
    handle.child = true;
    return handle;
  }
  [[nodiscard]] run::ProcessState poll(const run::ProcessHandle&) override { return {false, 0}; }
  [[nodiscard]] hefesto::diag::Status signal(const run::ProcessHandle&, run::Signal) override {
    return hefesto::diag::Done{};
  }
  [[nodiscard]] std::optional<run::ProcessHandle> reattach(const run::ProcessRecord&) override {
    return std::nullopt;
  }
};

/// The process-wide flow runtime, routed to the recording host once.
std::shared_ptr<RecordingHost> recording_host() {
  static const std::shared_ptr<RecordingHost> host = [] {
    auto made = std::make_shared<RecordingHost>();
    run::FlowRuntime& runtime = run::flow_runtime();
    runtime.set_host(made);
    runtime.set_pacer(std::make_shared<run::ManualPacer>());
    runtime.set_login_environment({{"HOME", "/p"}, {"PATH", "/usr/bin:/bin"}});
    runtime.preferences = "/p/.prefs/preferences.json";
    runtime.scratch = "/p/.prefs/flow";
    return made;
  }();
  return host;
}

struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  hefesto::cmd::Dispatcher dispatcher{registry, services.view(), project, script};

  explicit Session(bool magic_compat) {
    project.compat.magic_compat = magic_compat;
    (void)hefesto::cmd::register_all_commands(registry);
    dispatcher.set_editor(&editor);
    hefesto::platform::FileSystem& fs = services.view().files;
    (void)fs.create_directories("/p/blocks");
    (void)fs.create_directories("/p/src/final/lef");
    (void)fs.create_directories("/p/src/final/nl");
    (void)fs.write_atomic("/t/fuzz.tech", kTech);
    (void)fs.write_atomic("/p/src/final/lef/spm.lef", kLef);
    (void)fs.write_atomic("/p/src/final/nl/spm.nl.v", kNetlist);
    run("tech load /t/fuzz.tech -noprompt");
    (void)hefesto::digital::open_project_blocks(editor, "/p", &fs);
    if (editor.technology != nullptr) {
      auto top = editor.cells.create("top", editor.technology->plane_count());
      if (top.ok()) {
        top.value()->flags().available = true;
        editor.edit_cell = top.value();
        editor.edit_root = top.value();
      }
    }
  }

  void run(std::string_view line) {
    (void)hefesto::ui::run_command_line(dispatcher, line, hefesto::cmd::Origin::script);
  }
};

bool allowed(std::string_view line) {
  const std::string_view word = line.substr(0, line.find_first_of(" \t"));
  return std::find(kCommands.begin(), kCommands.end(), word) != kCommands.end();
}

/// One command per line, no Tcl substitution, bounded length and numbers.
bool bounded(std::string_view line) {
  if (line.size() > kMaxLineLength || line.find_first_of("[]$;\\") != std::string_view::npos) {
    return false;
  }
  std::size_t digits = 0;
  for (const char c : line) {
    digits = std::isdigit(static_cast<unsigned char>(c)) != 0 ? digits + 1 : 0;
    if (digits > kMaxDigits) {
      return false;
    }
  }
  return true;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  if (size == 0) {
    return 0;
  }
  const std::shared_ptr<RecordingHost> host = recording_host();
  host->started_ended = (data[0] & 2U) != 0;
  host->launches.clear();
  Session session((data[0] & 1U) == 0);
  const std::string text{hefesto::fuzz::as_text(data + 1, size - 1)};
  std::size_t lines = 0;
  std::size_t start = 0;
  while (start <= text.size() && lines < kMaxLines) {
    const std::size_t end = std::min(text.find('\n', start), text.size());
    const std::string_view line(text.data() + start, end - start);
    if (allowed(line) && bounded(line)) {
      session.run(line);
      ++lines;
    }
    start = end + 1;
  }
  return 0;
}

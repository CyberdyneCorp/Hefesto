// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// iPadOS core paths of the digital flow on the iOS simulator
// (openspec/changes/m10-digital-flow design D20, "iPadOS core paths (stored
// block load, stored run browse)"; capabilities digital-flow-block-import
// "Platform availability" and digital-flow-results "Untrusted results and
// platform availability"). Built for the iphonesimulator SDK and started by
// CI with `xcrun simctl spawn`, so digital::build_platform() is the real
// iOS build's answer (ipados), not a flag set by a test.
//
//   1. A block is imported into a scratch "desktop" project, the store set
//      to the desktop platform as the desktop app's is (the import runs on
//      the desktop only).
//   2. Its blocks/ folder is copied into a scratch "iPad" project, opened
//      with the build's platform: the block lists, loads, switches between
//      its abstract and full representations; import is refused with
//      DIGITAL-BLOCK-011.
//   3. The stored LibreLane run of tests/unit/digital/data/results/spm_run
//      is browsed with `flow results` and `flow runs`; `flow run` is refused
//      with DIGITAL-RUN-001.
//
// Usage: HefestoDigitalProbe <tests/unit/digital/data> <scratch folder>
// Prints one line per check and exits 0 when every check passes.

#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "../unit/digital/block/block_tech.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/format.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/digital/block/import/import.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/platform.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/input/style.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/ui/line.hpp"

namespace {

namespace fs = std::filesystem;
using namespace hefesto;

int g_failures = 0;

void check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_failures;
}

/// A dispatcher with every command and an editor over the block technology,
/// its blocks indexed from `project`.
struct Session {
  platform::PortableServices services{platform::PortableOptions{{}, {}, false, /*inline_tasks=*/true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit Session(const fs::path& folder) {
    (void)cmd::register_all_commands(registry);
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    platform::MemoryFileSystem tech_files;
    diag::CollectingSink quiet;
    auto loaded = tech::load_technology_text(digital::test::kBlockTech, "/t/sky130A.tech", tech_files,
                                             tech::LoadOptions{}, quiet);
    check(loaded.ok(), "the block technology loads");
    if (!loaded.ok()) return;
    editor.technology = loaded.value();
    editor.mask.output_styles = mask::read_output_styles(*editor.technology, quiet, project.compat);
    editor.mask.input_styles = mask::read_input_styles(*editor.technology, project.compat, quiet);
    fs::create_directories(folder);
    (void)digital::open_project_blocks(editor, folder);
  }

  /// The last result of a command line.
  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : ui::run_command_line(*dispatcher, line, cmd::Origin::cli)) last = std::move(r);
    return last;
  }

  /// Runs `line` and checks that it succeeds.
  void expect_ok(std::string_view line) {
    const cmd::CommandResult r = run(line);
    std::string why;
    if (!r.ok() && !r.diagnostics.empty()) why = ": " + diag::format_text(r.diagnostics.front());
    check(r.ok(), std::string{line} + why);
  }

  /// Runs `line` and checks that it fails with `code`.
  void expect_refused(std::string_view line, std::string_view code) {
    const cmd::CommandResult r = run(line);
    const bool coded = !r.diagnostics.empty() && r.diagnostics.front().code == code;
    check(!r.ok() && coded, std::string{line} + " is refused with " + std::string{code});
  }
};

/// Step 1: the block imported on the desktop.
void import_on_desktop(const fs::path& data, const fs::path& project) {
  Session desktop{project};
  digital::BlockStore& store = digital::block_store(desktop.editor);
  store.set_platform(digital::HostPlatform::desktop);
  digital::ImportSource source;
  source.kind = digital::ImportKind::run_final;
  source.path = data / "spm_final";
  auto plan = digital::plan_import(source, digital::project_view(desktop.editor, store.files()), store.limits());
  check(plan.ok(), "the desktop plans the import of spm_final");
  if (plan.ok()) check(digital::commit_import(desktop.editor, plan.value()).ok(), "the desktop stores block spm");
}

/// Steps 2 and 3: the same project and a stored run on iPadOS.
void browse_on_ipad(const fs::path& data, const fs::path& project) {
  Session ipad{project};
  check(digital::block_store(ipad.editor).platform() == digital::HostPlatform::ipados,
        "the block store runs with the iPadOS platform");
  ipad.expect_ok("block list");
  ipad.expect_ok("block info spm");
  ipad.expect_ok("block representation spm abstract");
  ipad.expect_ok("block representation spm full");
  ipad.expect_refused("block import " + (data / "ctrl_final").string(), digital::codes::kDesktopOnly);
  const fs::path design = data / "results" / "spm_run";
  ipad.expect_ok("flow results " + (design / "runs" / "fixture").string());
  ipad.expect_ok("flow runs " + design.string());
  ipad.expect_refused("flow run " + design.string(), digital::codes::kRunDesktopOnly);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: HefestoDigitalProbe <tests/unit/digital/data> <scratch folder>\n");
    return 2;
  }
  const fs::path data{argv[1]};
  const fs::path scratch{argv[2]};
  check(digital::build_platform() == digital::HostPlatform::ipados, "the build's platform is iPadOS");
  std::error_code ec;
  fs::remove_all(scratch, ec);
  import_on_desktop(data, scratch / "desktop");
  fs::create_directories(scratch / "ipad");
  fs::copy(scratch / "desktop" / "blocks", scratch / "ipad" / "blocks", fs::copy_options::recursive, ec);
  check(!ec, "the stored block is copied into the iPad project");
  browse_on_ipad(data, scratch / "ipad");
  std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

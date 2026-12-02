// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the `iroute`, `*iroute` and `*mzroute` command lines
// (capability router-maze-iroute; hefesto-testing-strategy "Parser
// fuzzing"; m10-plot-route design D20, tasks.md 11.4). The first byte
// selects the mode (bit 0: magic-compat OFF; bit 1: a selection over B;
// bit 2: the box over B); every other line of the input is one command
// line, run only when it starts with `iroute`, `*iroute`, `*mzroute`,
// `box`, `select` or `undo`, at most kMaxLines of them.
//
// The session is tests/data/wiring/wire.tech with an `irouter` style and a
// small cell with labels A and B, loaded in an in-memory file system with
// one layout window. `iroute saveParameters` is skipped (it writes to the
// local disk). Every line is bounded before it runs: a number of
// more than kMaxDigits digits is refused (so coordinates stay near the
// cell), and the style's bloomLimit is reset to at most kMaxBlooms, so no
// search runs long; `-timeout` deadlines end with their command. The
// command must not crash or hang.
//
// Owner: IROUTE.

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "fuzz_common.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace {

constexpr std::size_t kMaxLines = 24;
constexpr std::size_t kMaxLineLength = 240;
constexpr std::size_t kMaxDigits = 4;
constexpr int kMaxBlooms = 200;

constexpr std::string_view kStyle =
    "\nmzrouter\n"
    "style irouter\n"
    "layer m2 32 64 256 1\n"
    "layer m1 64 32 256 1\n"
    "contact via metal1 metal2 1024\n"
    "end\n";

constexpr std::string_view kCell =
    "magic\ntech wiretest\ntimestamp 0\n"
    "<< metal1 >>\nrect 0 0 4 4\nrect 100 0 104 4\nrect 50 -30 54 30\n"
    "<< metal2 >>\nrect 0 0 4 4\n"
    "<< labels >>\nrlabel metal1 0 0 4 4 0 A\nrlabel metal1 100 0 104 4 0 B\n<< end >>\n";

constexpr std::array<std::string_view, 6> kCommands = {"iroute", "*iroute", "*mzroute", "box", "select", "undo"};

struct Session {
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project;
  hefesto::cmd::ScriptSession script{project};
  hefesto::cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  hefesto::cmd::Dispatcher dispatcher{registry, services.view(), project, script};

  bool run(std::string_view line) {
    bool ok = true;
    for (const auto& r : hefesto::ui::run_command_line(dispatcher, line, hefesto::cmd::Origin::script)) {
      ok = ok && r.ok();
    }
    return ok;
  }
};

/// The line names one of the commands this target exercises, and is not
/// `iroute saveParameters` (it writes to the local disk).
bool allowed(std::string_view line) {
  const std::size_t gap = line.find_first_of(" \t");
  const std::string_view word = line.substr(0, gap);
  if (std::find(kCommands.begin(), kCommands.end(), word) == kCommands.end()) {
    return false;
  }
  const std::size_t next = gap == std::string_view::npos ? gap : line.find_first_not_of(" \t", gap);
  if (word != "iroute" || next == std::string_view::npos || next + 1 >= line.size()) {
    return true;
  }
  return std::tolower(static_cast<unsigned char>(line[next])) != 's' ||
         std::tolower(static_cast<unsigned char>(line[next + 1])) != 'a';
}

/// No run of more than kMaxDigits digits, no Tcl substitution or command
/// separator (the line is one command), and a bounded length.
bool bounded(std::string_view line) {
  if (line.size() > kMaxLineLength || line.find_first_of("[]$;\\{}\"") != std::string_view::npos) {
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

/// Every search stops after at most kMaxBlooms blooms.
void bound_search(hefesto::editor::EditorState& editor) {
  if (editor.iroute.irouter) {
    int& limit = editor.iroute.irouter->bloom_limit;
    if (limit <= 0 || limit > kMaxBlooms) {
      limit = kMaxBlooms;  // 0 is Magic's "no limit"
    }
  }
}

bool set_up(Session& s, bool magic_compat) {
  s.project.compat.magic_compat = magic_compat;
  if (!hefesto::cmd::register_all_commands(s.registry)) {
    return false;
  }
  s.dispatcher.set_editor(&s.editor);
  hefesto::platform::FileSystem& fs = s.services.view().files;
  (void)fs.create_directories("/w");
  static const std::string tech = hefesto::fuzz::source_file("tests/data/wiring/wire.tech") + std::string{kStyle};
  if (!fs.write_atomic("/w/wire.tech", tech).ok() || !fs.write_atomic("/w/top.mag", std::string{kCell}).ok()) {
    return false;
  }
  if (!s.run("tech load /w/wire -noprompt") || !s.run("addpath /w") || !s.run("load top")) {
    return false;
  }
  hefesto::db::CellDef* top = s.editor.cells.find("top");
  if (top == nullptr) {
    return false;
  }
  top->flags().no_edit = false;
  s.editor.edit_cell = top;
  s.editor.edit_root = top;
  s.editor.edit_transform = hefesto::db::kIdentity;
  return s.editor.windows.size() != 0 || s.editor.windows.open_frame(top).ok();
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto [mode, rest] = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  Session s;
  if (!set_up(s, (mode & 1U) == 0)) {
    return 0;
  }
  if ((mode & 2U) != 0) {
    (void)s.run("box 100 0 104 4");
    (void)s.run("select area metal1");
  }
  if ((mode & 4U) != 0) {
    (void)s.run("box 100 0 104 4");
  }
  std::size_t lines = 0;
  std::size_t at = 0;
  while (at < rest.size() && lines < kMaxLines) {
    const std::size_t end = std::min(rest.find('\n', at), rest.size());
    const std::string_view line = hefesto::fuzz::trimmed_line(rest.substr(at, end - at));
    at = end + 1;
    if (!allowed(line) || !bounded(line)) {
      continue;
    }
    ++lines;
    bound_search(s.editor);
    (void)s.run(line);
  }
  return 0;
}

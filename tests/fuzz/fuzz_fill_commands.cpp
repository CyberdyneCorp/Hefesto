// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for crafted `fillgen` and `density` command lines
// (capability tapeout-fill-and-density "Fill and density commands", "Fill
// and density input limits"; openspec/changes/m13-tapeout-fill design D17,
// tasks.md 9.1). The first byte selects magic-compat (bit 0 set: OFF); every
// other line of the input is one command line, run only when it starts with
// `fillgen`, `density` or `property` (crafted HEFESTO_NOFILL and
// HEFESTO_FILL_DIGEST values on the root cell), at most kMaxLines of them.
//
// The session is an in-memory file system and a technology named
// `ihp-sg13g2` (so the bundled IHP recipes and rule sets apply) with a
// `gdsii` style writing nwell as the 189/0 boundary, m1 as 8/0 and m2 as
// 10/0, and a root cell `chip` holding paint, a use `u1` and a fill cell.
// Coordinates stay small (no number of more than kMaxDigits digits), so a
// density check stays fast. The commands must not crash, hang or leak.
//
// Owner: COMMANDS.

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "fuzz_common.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/line.hpp"

namespace {

constexpr std::size_t kMaxLines = 16;
constexpr std::size_t kMaxLineLength = 200;
constexpr std::size_t kMaxDigits = 5;
constexpr std::array<std::string_view, 3> kCommands = {"fillgen", "density", "property"};

namespace mask = hefesto::mask;
namespace tech = hefesto::tech;
namespace db = hefesto::db;

void add_layer(mask::OutputStyle& s, const char* name, tech::TileType type, int layer, int datatype) {
  mask::LayerOp op;
  op.kind = mask::OpKind::op_or;
  op.types.set(type);
  mask::OutputLayer out;
  out.name = name;
  out.ops = {op};
  out.gds = mask::GdsLayer{layer, datatype};
  s.layers.push_back(std::move(out));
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
    tech::TechnologyBuilder b;
    b.set_name("ihp-sg13g2");
    (void)b.add_plane("well");
    (void)b.add_plane("metal1");
    (void)b.add_plane("metal2");
    const tech::TileType nwell = b.add_type("well", "nwell").value();
    const tech::TileType m1 = b.add_type("metal1", "m1").value();
    const tech::TileType m2 = b.add_type("metal2", "m2").value();
    editor.technology = b.finalize().value();
    mask::OutputStyle s;
    s.name = "gdsii";
    s.scale.scale_factor = 1;
    add_layer(s, "prBoundary", nwell, 189, 0);
    add_layer(s, "Metal1", m1, 8, 0);
    add_layer(s, "Metal2", m2, 10, 0);
    s.radius = s.compute_halo();
    auto shared = std::make_shared<const mask::OutputStyle>(s);
    editor.mask.output_styles.styles = {shared};
    editor.mask.output_styles.base = {shared};
    editor.mask.output_styles.current = 0;
    build_cells(nwell, m1, m2);
  }

  void build_cells(tech::TileType nwell, tech::TileType m1, tech::TileType m2) {
    const std::size_t planes = editor.technology->plane_count();
    db::CellDef* top = editor.cells.create("chip", planes).value();
    db::CellDef* block = editor.cells.create("analog", planes).value();
    db::CellDef* fill = editor.cells.create("chip_fill", planes).value();
    for (db::CellDef* def : {top, block, fill}) {
      def->flags().available = true;
    }
    (void)db::paint_type(*top, *editor.technology, db::Rect{0, 0, 2000, 2000}, nwell);
    (void)db::paint_type(*top, *editor.technology, db::Rect{0, 0, 700, 2000}, m1);
    (void)db::paint_type(*block, *editor.technology, db::Rect{0, 0, 50, 50}, m2);
    (void)db::paint_type(*fill, *editor.technology, db::Rect{900, 900, 905, 905}, m2);
    db::PlaceOptions at;
    at.id = "u1";
    (void)db::place(*top, *block, at);
    (void)db::place(*top, *fill, db::PlaceOptions{});
    db::recompute_bbox(*top);
    editor.edit_cell = top;
  }

  void run(std::string_view line) { (void)hefesto::ui::run_command_line(dispatcher, line, hefesto::cmd::Origin::script); }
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

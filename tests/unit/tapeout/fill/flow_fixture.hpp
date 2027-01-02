// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fixture of the fill flow tests (m13-tapeout-fill round 3): a console
// session (every command registered) on an in-memory file system with a
// synthetic sky130 variant `sky130T` in /pdk/sky130T/libs.tech/magic: a technology with
// `comment`, `diff` (no style reads it), `metal1`, `obsm1`, `fillm1` and `bound`, a gdsii style (FIXED_BBOX
// is 235/4 both ways), a wafflefill
// style with variants () and (tiled) (topbox, slots, and-not, and,
// shrink/grow, as the sky130 style builds its fill), and a metfill style
// (bbox top, slots, the obstruction of metal1, fillm1 and obsm1); the same
// text as `sky130T-GDS.tech` but for what fillt_gds_tech() says; and a PDK pack fill.json with a tiled and a
// paint recipe. Written by the test, never copied from a PDK.
//
// Owner: SKYFILL, GFFILL and FILLCELL tests.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/ui/line.hpp"

namespace hefesto::tapeout::fill::test {

inline const platform::Path kFilltMagic{"/pdk/sky130T/libs.tech/magic"};

/// The synthetic technology (lambda 10 nm; CIF rules in nanometres).
inline std::string fillt_tech() {
  return "tech\n    format 35\n    sky130T\nend\n\nversion\n    version 1.0\nend\n\n"
         "planes\n    comment\n    active\n    metal1\n    obs\n    fill\n    bound\nend\n\n"
         "types\n    bound bound\n    comment comment\n    active diff\n    metal1 metal1\n    obs obsm1\n"
         "    fill fillm1\nend\n\n"
         "contact\nend\n\nstyles\n    styletype mos\n    metal1 20\nend\n\ncompose\nend\n\nconnect\nend\n\n"
         "cifoutput\n"
         "style gdsii\n    scalefactor 10 nanometers\n"
         "    layer MET1 metal1\n        calma 68 20\n"
         "    layer COMMENTL comment\n        calma 236 0\n"
         "    templayer CELLBOUND\n        boundary\n    layer BOUND CELLBOUND\n        calma 235 4\n\n"
         "style wafflefill variants (),(tiled)\n    scalefactor 10 nanometers\n    gridlimit 5\n"
         "    variants ()\n    templayer topbox\n        bbox top\n"
         "    variants (tiled)\n    templayer topbox comment\n        shrink 1500\n"
         "    variants *\n"
         "    templayer obstruct_m1 metal1,obsm1\n        grow 3000\n"
         "    templayer met1fill topbox\n        slots 0 2000 1000 0 2000 1000 0 0\n"
         "        and-not obstruct_m1\n        and topbox\n        shrink 995\n        grow 995\n"
         "    layer MET1FILL met1fill\n        calma 68 99\n\n"
         "style metfill\n    scalefactor 10 nanometers\n"
         "    templayer geometry\n        bbox top\n        slots 0 2000 1000 0 2000 1000 0 0\n"
         "    templayer obstruct metal1,fillm1,obsm1\n        grow 2010\n"
         "    layer met1fill geometry\n        and-not obstruct\n        shrink 995\n        grow 995\n"
         "        calma 68 4\n"
         "end\n\n"
         "cifinput\nstyle gdsii\n    scalefactor 10 nanometers\n"
         "    layer metal1 MET1\n        calma MET1 68 20\n"
         "    layer comment COMMENTL\n        calma COMMENTL 236 0\n"
         "    templayer boundary BOUND\n        boundary\n        calma BOUND 235 4\n"
         "end\n\ndrc\nend\n\nextract\nstyle generic\n   cscale 1\n   lambda 1\n   step 10\n   sidehalo 0\nend\n";
}

/// The `-GDS.tech` of the variant: the same, but the comment layer is named
/// as sky130A-GDS.tech names it, and 235/4 is read as paint, not FIXED_BBOX.
inline std::string fillt_gds_tech() {
  std::string text = fillt_tech();
  const auto swap = [&](std::string_view from, std::string_view to) {
    const std::size_t at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
  };
  swap("    comment comment\n", "    comment COMMENT,comment\n");
  swap("    templayer boundary BOUND\n        boundary\n", "    layer bound BOUND\n");
  return text;
}

/// The PDK pack's recipes: `fillt-tiled` (default; 20 um tiles, 1.6 um
/// halo, x28 table 68/99 -> 36/28) and `fillt-paint` (met1fill as fillm1;
/// difffill on request).
inline std::string fillt_recipes() {
  const std::string trace = R"("source": {"file": "test", "ref": "test", "rule": "synthetic"})";
  return R"({"schema": 1, "family": "sky130", "recipes": [)"
         R"({"id": "fillt-tiled", "pdks": ["sky130T"], "default": true, "kind": "magic-tiled-style",)"
         R"( "tech": "<variant>-GDS.tech", "style": "wafflefill", "variant": "tiled", "tile_um": 20, "halo_um": 1.6,)"
         R"( "options": {"clamp": "reference", "gds_layers": "x99"},)"
         R"( "layers": [{"name": "met1fill", "gds": [68, 99], )" +
         trace + R"(}], "x28_map": [{"from": [68, 99], "to": [36, 28]}], "x28_source": {"file": "test", "ref": "test",)"
                 R"( "rule": "synthetic"}, )" +
         trace +
         R"(}, {"id": "fillt-paint", "pdks": ["sky130T"], "kind": "magic-paint-style", "style": "metfill",)"
         R"( "layers": [{"name": "difffill", "paint_type": "fillm1", "gds": [65, 4], "on_request": true, )" +
         trace + R"(}, {"name": "met1fill", "paint_type": "fillm1", "gds": [68, 4], )" + trace + "}], " + trace +
         "}], \"rule_sets\": []}\n";
}

struct FillConsole {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit FillConsole(bool magic_compat = true) {
    project.compat.magic_compat = magic_compat;
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->set_typed_abbreviations(false);
    REQUIRE(fs().create_directories(kFilltMagic).ok());
    REQUIRE(fs().write_atomic(kFilltMagic / "sky130T.tech", fillt_tech()).ok());
    REQUIRE(fs().write_atomic(kFilltMagic / "sky130T-GDS.tech", fillt_gds_tech()).ok());
    REQUIRE(fs().create_directories("/pdk/sky130T/libs.tech/hefesto").ok());
    REQUIRE(fs().write_atomic("/pdk/sky130T/libs.tech/hefesto/fill.json", fillt_recipes()).ok());
    REQUIRE(fs().create_directories("/work").ok());
    const auto loaded = run("tech load " + (kFilltMagic / "sky130T.tech").string() + " -noprompt");
    INFO(first_error(loaded));
    REQUIRE(loaded.ok());
    (void)editor.windows.open_frame(nullptr);  // a layout window: `load` sets its root cell
    editor.cell_session.host = cell::make_memory_file_host(fs());  // cells read from /work are writable
  }

  platform::FileSystem& fs() { return services.files(); }

  /// Runs a command line; the result of its last command.
  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      last = std::move(r);
    }
    return last;
  }

  /// Runs every line; REQUIREs each to succeed.
  void script_lines(const std::vector<std::string>& lines) {
    for (const std::string& line : lines) {
      const auto result = run(line);
      INFO(line << ": " << first_error(result));
      REQUIRE(result.ok());
    }
  }

  [[nodiscard]] std::string file(const platform::Path& path) {
    auto read = fs().read(path);
    REQUIRE(read.ok());
    return read.value();
  }

  static std::string first_error(const cmd::CommandResult& result) {
    for (const auto& d : result.diagnostics) {
      if (d.severity == diag::Severity::error) {
        return d.code + ": " + d.text;
      }
    }
    return {};
  }

  static std::string first_code(const cmd::CommandResult& result) {
    for (const auto& d : result.diagnostics) {
      if (d.severity == diag::Severity::error) {
        return d.code;
      }
    }
    return result.diagnostics.empty() ? std::string{} : result.diagnostics.front().code;
  }
};

/// One element of a GDS stream: its layer, datatype and bounding box.
struct GdsShape {
  int layer = 0;
  int datatype = 0;
  std::int32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

/// The BOUNDARY elements of an uncompressed GDS stream.
inline std::vector<GdsShape> gds_shapes(const std::string& s) {
  const auto u16 = [&](std::size_t at) {
    return (static_cast<unsigned>(static_cast<unsigned char>(s[at])) << 8U) | static_cast<unsigned char>(s[at + 1]);
  };
  const auto i32 = [&](std::size_t at) {
    return static_cast<std::int32_t>((u16(at) << 16U) | u16(at + 2));
  };
  std::vector<GdsShape> out;
  GdsShape cur;
  bool boundary = false;
  for (std::size_t at = 0; at + 4 <= s.size();) {
    const std::size_t length = u16(at);
    if (length < 4 || at + length > s.size()) {
      break;
    }
    const auto type = static_cast<unsigned char>(s[at + 2]);
    if (type == 0x08) {
      boundary = true;
    } else if (type == 0x0D) {
      cur.layer = static_cast<int>(u16(at + 4));
    } else if (type == 0x0E) {
      cur.datatype = static_cast<int>(u16(at + 4));
    } else if (type == 0x10) {
      cur.x0 = cur.y0 = INT32_MAX;
      cur.x1 = cur.y1 = INT32_MIN;
      for (std::size_t p = at + 4; p + 8 <= at + length; p += 8) {
        cur.x0 = std::min(cur.x0, i32(p));
        cur.y0 = std::min(cur.y0, i32(p + 4));
        cur.x1 = std::max(cur.x1, i32(p));
        cur.y1 = std::max(cur.y1, i32(p + 4));
      }
    } else if (type == 0x11) {
      if (boundary) {
        out.push_back(cur);
      }
      cur = GdsShape{};
      boundary = false;
    }
    at += length;
  }
  return out;
}

/// A GDS stream with the date fields of BGNLIB and BGNSTR zeroed.
inline std::string without_dates(std::string gds) {
  for (std::size_t at = 0; at + 4 <= gds.size();) {
    const std::size_t length =
        (static_cast<std::size_t>(static_cast<unsigned char>(gds[at])) << 8U) | static_cast<unsigned char>(gds[at + 1]);
    if (length < 4 || at + length > gds.size()) {
      break;
    }
    const auto type = static_cast<unsigned char>(gds[at + 2]);
    if (type == 0x01 || type == 0x05) {
      for (std::size_t i = at + 4; i < at + length; ++i) {
        gds[i] = '\0';
      }
    }
    at += length;
  }
  return gds;
}

}  // namespace hefesto::tapeout::fill::test

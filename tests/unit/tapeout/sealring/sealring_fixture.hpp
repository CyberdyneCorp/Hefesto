// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared fixtures of the tapeout/sealring unit tests: synthetic sky130 seal
// ring templates (the shapes of the PDK's, with every token the reference
// substitutes, written by the test, never copied from the PDK), a console
// session on an in-memory file system whose technology is loaded from a
// PDK-like `<variant>/libs.tech/magic/` folder, and GDS helpers.
//
// Owner: SCAFFOLD (shared by RECIPE, SKY and CMD tests).

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/ui/line.hpp"

namespace hefesto::tapeout::sealring::test {

#define SEALRING_TAGS(req) "[cap:tapeout-seal-ring][req:" req "]"

/// The folder of the synthetic PDK in the in-memory file system.
inline const platform::Path kPdkMagic{"/pdk/sky130A/libs.tech/magic"};

inline std::string polygon(std::string_view layer, std::string_view rect) {
  return "magic\ntech sky130seal_ring\nmagscale 1 2\ntimestamp 1584558827\n<< " + std::string{layer} + " >>\nrect " +
         std::string{rect} + "\n<< end >>\n";
}

inline std::string use(std::string_view cell, std::string_view box) {
  return "use " + std::string{cell} + "  " + std::string{cell} + "_0\ntimestamp 1584558827\ntransform 1 0 0 0 1 0\nbox " +
         std::string{box} + "\n";
}

/// The 26 template cells and the technology, by file name.
inline std::map<std::string, std::string> synthetic_templates() {
  std::map<std::string, std::string> files;
  std::string corner = "magic\ntech sky130seal_ring\nmagscale 1 2\ntimestamp 1584562315\n<< type81_52 >>\n"
                       "rect 0 20320 20320 51210\nrect 0 0 51200 20320\n";
  for (const std::string_view name : sky130::kPolygons) {
    if (name == "sr_polygon00039") {
      // scale 10: the 256000 token is swidth x 5 (the reference's note).
      files[std::string{name} + ".mag"] =
          "magic\ntech sky130seal_ring\nmagscale 1 10\ntimestamp 1584558827\n<< type81_1 >>\n"
          "tri 0 0 2772 5999 se\nrect 2772 0 256000 6000\n<< end >>\n";
    } else {
      files[std::string{name} + ".mag"] = polygon("type48", "290 2244 350 51210");
    }
    corner += use(name, "0 0 51200 51210");
  }
  corner += use("nikon_sealring_shape", "0 0 800 800");
  corner += "<< end >>\n";
  files["seal_ring_corner.mag"] = corner;
  files["nikon_sealring_shape.mag"] = polygon("type48", "0 0 800 800");
  files["sealring_slots.mag"] = polygon("type22_22", "9500 285 9700 355");
  files["seal_ring_slots_array.mag"] =
      "magic\ntech sky130seal_ring\nmagscale 1 2\ntimestamp 1584629764\nuse sealring_slots  sealring_slots_Y\n"
      "array 0 7 5000 0 0 430\ntimestamp 1584628639\ntransform 0 -1 1000 1 0 -7000\nbox 9500 285 12200 715\n"
      "use sealring_slots  sealring_slots_X\narray 0 7 5000 0 0 430\ntimestamp 1584628639\n"
      "transform 1 0 -7000 0 1 0\nbox 9500 285 12200 715\n<< end >>\n";
  files["seal_ring_corner_abstract.mag"] =
      "magic\ntech sky130A\ntimestamp 1625444453\n<< obsactive >>\nrect 145 1095 355 25605\n"
      "rect 895 345 25600 355\n<< locali >>\nrect 100 100 500 500\n<< end >>\n";
  files["sky130seal_ring.tech"] =
      "tech\n   30\n   sky130seal_ring\nend\n\nversion\n   version 0.0\nend\n\nplanes\n   plane22\n   plane48\n"
      "   plane81\nend\n\ntypes\n   plane22 type22_22\n   plane48 type48\n   plane81 type81_1\n   plane81 type81_52\n"
      "end\n\ncontact\nend\n\nstyles\n   styletype mos\nend\n\ncompose\nend\n\nconnect\nend\n\ncifoutput\nstyle generic\n   scalefactor 1\n\n"
      "   layer GDS22_22 type22_22\n   calma 22 22\n\n   layer GDS48 type48\n   calma 48 0\n\n"
      "   layer GDS81_1 type81_1\n   calma 81 1\n\n   layer GDS81_52 type81_52\n   calma 81 52\nend\n\n"
      "cifinput\nend\n\ndrc\nend\n\nextract\nstyle generic\n   cscale 1\n   lambda 1\n   step 10\n   sidehalo 0\nend\n\nplot\n  style pnm\nend\n";
  return files;
}

/// The built-in `minimum` technology renamed (a session technology named
/// like a PDK variant), loaded from `file`.
inline std::shared_ptr<const tech::Technology> named_technology(std::string_view name, const platform::Path& file,
                                                                platform::FileSystem& fs) {
  std::string text{tech::builtin_technology_text()};
  const auto at = text.find("minimum");
  REQUIRE(at != std::string::npos);
  text.replace(at, 7, std::string{name});
  diag::CollectingSink sink;
  auto loaded = tech::load_technology_text(text, file, fs, tech::LoadOptions{}, sink);
  REQUIRE(loaded.ok());
  return loaded.value();
}

/// A console session (every command registered) on an in-memory file
/// system, with technology `tech_name` loaded from `<pdk>/<tech>.tech` and,
/// for sky130, the synthetic templates in `seal_ring_generator/`.
struct Console {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit Console(std::string_view tech_name = "sky130A", bool templates = true) {
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->set_typed_abbreviations(false);
    const platform::Path magic = platform::Path{"/pdk"} / std::string{tech_name} / "libs.tech/magic";
    REQUIRE(fs().create_directories(magic).ok());
    editor.technology = named_technology(tech_name, magic / (std::string{tech_name} + ".tech"), fs());
    if (templates) {
      install_templates(magic / "seal_ring_generator", synthetic_templates());
    }
  }

  platform::FileSystem& fs() { return services.files(); }

  void install_templates(const platform::Path& dir, const std::map<std::string, std::string>& files) {
    REQUIRE(fs().create_directories(dir).ok());
    for (const auto& [name, text] : files) {
      REQUIRE(fs().write_atomic(dir / name, text).ok());
    }
  }

  void compat(bool on) { project.compat.magic_compat = on; }

  /// Runs a command line; the result of its last command.
  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      last = std::move(r);
    }
    return last;
  }

  [[nodiscard]] bool exists(const platform::Path& path) { return fs().exists(path); }

  [[nodiscard]] std::string file(const platform::Path& path) {
    auto read = fs().read(path);
    REQUIRE(read.ok());
    return read.value();
  }
};

/// The code of the first error of a result, else of its first diagnostic.
inline std::string first_code(const cmd::CommandResult& result) {
  for (const auto& d : result.diagnostics) {
    if (d.severity == diag::Severity::error) {
      return d.code;
    }
  }
  return result.diagnostics.empty() ? std::string{} : result.diagnostics.front().code;
}

inline std::string first_text(const cmd::CommandResult& result) {
  for (const auto& d : result.diagnostics) {
    if (d.severity == diag::Severity::error) {
      return d.text;
    }
  }
  return result.diagnostics.empty() ? std::string{} : result.diagnostics.front().text;
}

/// A GDS stream with the date fields of BGNLIB and BGNSTR zeroed (the only
/// allowed difference between runs, "iPad generation").
inline std::string without_dates(std::string gds) {
  std::size_t at = 0;
  while (at + 4 <= gds.size()) {
    const std::size_t length =
        (static_cast<std::size_t>(static_cast<unsigned char>(gds[at])) << 8U) | static_cast<unsigned char>(gds[at + 1]);
    const auto type = static_cast<unsigned char>(gds[at + 2]);
    if (length < 4 || at + length > gds.size()) {
      break;
    }
    if (type == 0x01 || type == 0x05) {  // BGNLIB, BGNSTR
      for (std::size_t i = at + 4; i < at + length; ++i) {
        gds[i] = '\0';
      }
    }
    at += length;
  }
  return gds;
}

}  // namespace hefesto::tapeout::sealring::test

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared setup of the seal ring fuzz targets (tapeout-seal-ring "Seal ring
// input limits"; openspec/changes/m13-tapeout-sealring design D15): a
// console session on an in-memory file system with a technology named like
// a PDK variant, and synthetic sky130 seal ring templates of the PDK's
// shape (written here, never copied from the PDK). Failures of the setup
// abort: they are bugs of the target, not findings.
//
// Owner: FUZZ.

#pragma once

#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>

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

namespace hefesto::fuzz::sealring {

namespace sky130 = hefesto::tapeout::sealring::sky130;

inline void require(bool ok) {
  if (!ok) {
    std::abort();
  }
}

inline std::string polygon(std::string_view layer, std::string_view rect) {
  return "magic\ntech sky130seal_ring\nmagscale 1 2\ntimestamp 1584558827\n<< " + std::string{layer} + " >>\nrect " +
         std::string{rect} + "\n<< end >>\n";
}

/// The templates and the technology, by file name, as the PDK lays them out.
inline std::map<std::string, std::string> synthetic_templates() {
  std::map<std::string, std::string> files;
  std::string corner = "magic\ntech sky130seal_ring\nmagscale 1 2\ntimestamp 1584562315\n<< type81_52 >>\n"
                       "rect 0 20320 20320 51210\nrect 0 0 51200 20320\n";
  for (const std::string_view name : sky130::kPolygons) {
    files[std::string{name} + ".mag"] = polygon("type48", "290 2244 350 51210");
    corner += "use " + std::string{name} + "  " + std::string{name} +
              "_0\ntimestamp 1584558827\ntransform 1 0 0 0 1 0\nbox 0 0 51200 51210\n";
  }
  corner += "use nikon_sealring_shape  nikon_sealring_shape_0\ntimestamp 1584558827\ntransform 1 0 0 0 1 0\n"
            "box 0 0 800 800\n<< end >>\n";
  files["seal_ring_corner.mag"] = corner;
  files["nikon_sealring_shape.mag"] = polygon("type48", "0 0 800 800");
  files["sealring_slots.mag"] = polygon("type22_22", "9500 285 9700 355");
  files["seal_ring_slots_array.mag"] =
      "magic\ntech sky130seal_ring\nmagscale 1 2\ntimestamp 1584629764\nuse sealring_slots  sealring_slots_Y\n"
      "array 0 7 5000 0 0 430\ntimestamp 1584628639\ntransform 0 -1 1000 1 0 -7000\nbox 9500 285 12200 715\n"
      "use sealring_slots  sealring_slots_X\narray 0 7 5000 0 0 430\ntimestamp 1584628639\n"
      "transform 1 0 -7000 0 1 0\nbox 9500 285 12200 715\n<< end >>\n";
  files["seal_ring_corner_abstract.mag"] =
      "magic\ntech sky130A\ntimestamp 1625444453\n<< obsactive >>\nrect 145 1095 355 25605\n<< end >>\n";
  files["sky130seal_ring.tech"] =
      "tech\n   30\n   sky130seal_ring\nend\n\nversion\n   version 0.0\nend\n\nplanes\n   plane22\n   plane48\n"
      "   plane81\nend\n\ntypes\n   plane22 type22_22\n   plane48 type48\n   plane81 type81_1\n   plane81 type81_52\n"
      "end\n\ncontact\nend\n\nstyles\n   styletype mos\nend\n\ncompose\nend\n\nconnect\nend\n\ncifoutput\nstyle generic\n"
      "   scalefactor 1\n\n   layer GDS22_22 type22_22\n   calma 22 22\n\n   layer GDS48 type48\n   calma 48 0\n\n"
      "   layer GDS81_1 type81_1\n   calma 81 1\n\n   layer GDS81_52 type81_52\n   calma 81 52\nend\n\n"
      "cifinput\nend\n\ndrc\nend\n\nextract\nstyle generic\n   cscale 1\n   lambda 1\n   step 10\n   sidehalo 0\nend\n\n"
      "plot\n  style pnm\nend\n";
  return files;
}

/// A console session with every command registered, on an in-memory file
/// system, its technology (the built-in one renamed) loaded from
/// /pdk/<name>/libs.tech/magic/<name>.tech.
struct Session {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit Session(std::string_view tech_name) {
    require(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    dispatcher->set_typed_abbreviations(false);
    const platform::Path magic = magic_dir(tech_name);
    require(fs().create_directories(magic).ok());
    std::string text{tech::builtin_technology_text()};
    const auto at = text.find("minimum");
    require(at != std::string::npos);
    text.replace(at, 7, std::string{tech_name});
    diag::CollectingSink sink;
    auto loaded = tech::load_technology_text(text, magic / (std::string{tech_name} + ".tech"), fs(),
                                             tech::LoadOptions{}, sink);
    require(loaded.ok());
    editor.technology = loaded.value();
  }

  static platform::Path magic_dir(std::string_view tech_name) {
    return platform::Path{"/pdk"} / std::string{tech_name} / "libs.tech/magic";
  }

  platform::FileSystem& fs() { return services.files(); }

  void run(std::string_view line) {
    for (auto& result : ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      (void)result;
    }
  }

  /// Every file below `dir`, recursively.
  std::set<std::string> files_under(const platform::Path& dir) {
    std::set<std::string> out;
    auto listed = fs().list(dir);
    if (!listed.ok()) {
      return out;
    }
    for (const platform::Path& path : listed.value()) {
      out.insert(path.generic_string());
      out.merge(files_under(path));
    }
    return out;
  }
};

}  // namespace hefesto::fuzz::sealring

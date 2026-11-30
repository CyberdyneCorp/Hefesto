// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A command session for the maze engine's tests: an in-memory file
// system, the command dispatcher and an EditorState, so a test loads a
// technology and cells with the real `tech load` / `load` commands and
// gets the session's derived `irouter` style (route::refresh_session_styles).
// It also builds the route request `iroute route -slabel A -dlabel B` makes
// (irRoute's label lookup and layer choice) and compares paint.
//
// Owner: MZ.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/route/iroute/session.hpp"
#include "hefesto/route/maze/route.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/line.hpp"

namespace hefesto::route::maze::test {

struct MazeSession {
  platform::PortableServices services{platform::PortableOptions{{}, {}, true, true}};
  settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;

  explicit MazeSession(bool magic_compat = true) {
    project.compat.magic_compat = magic_compat;
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
  }

  void file(const std::string& path, const std::string& text) {
    REQUIRE(services.view().files.write_atomic(path, text).ok());
  }

  void run(std::string_view line) {
    for (const auto& r : ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      for (const auto& d : r.diagnostics) {
        UNSCOPED_INFO(d.code << ": " << d.text);
      }
      REQUIRE(r.ok());
    }
  }

  /// `load <dir>/<cell>` and make the cell the edit cell, as `load` does in
  /// Magic's layout window. The session's file host only reports files on
  /// disk as writeable, so a cell read from the in-memory file system comes
  /// in read-only and no edit cell is chosen; the cell is made editable here.
  void load(std::string_view dir, std::string_view cell) {
    run("load " + std::string(dir) + "/" + std::string(cell));
    db::CellDef* def = editor.cells.find(cell);
    REQUIRE(def != nullptr);
    def->flags().no_edit = false;
    editor.edit_cell = def;
    editor.edit_root = def;
    editor.edit_transform = db::kIdentity;
    editor.box_root = def;
  }

  [[nodiscard]] const tech::Technology& technology() const { return *editor.technology; }

  [[nodiscard]] MazeStyle irouter() const {
    REQUIRE(editor.iroute.irouter.has_value());
    return *editor.iroute.irouter;
  }

  [[nodiscard]] const db::Label& label(std::string_view text) const {
    REQUIRE(editor.edit_cell != nullptr);
    const auto& labels = editor.edit_cell->labels();
    const auto it = std::find_if(labels.begin(), labels.end(), [&](const db::Label& l) { return l.text == text; });
    REQUIRE(it != labels.end());
    return *it;
  }

  // irRoute's layer choice: the first active route layer (layer order)
  // connecting to the label's type.
  [[nodiscard]] tech::TileType route_layer_for(const MazeStyle& style, tech::TileType type) const {
    for (const RouteLayer& l : style.layers) {
      if (l.route.active && technology().connects_to(type).test(l.route.type)) {
        return l.route.type;
      }
    }
    FAIL("no active route layer connects to the label type");
    return tech::kSpace;
  }

  /// The request of `iroute route -slabel <from> -dlabel <to>` with `style`.
  [[nodiscard]] RouteRequest label_request(const MazeStyle& style, std::string_view from, std::string_view to) const {
    RouteRequest req;
    req.style = style;
    const db::Label& a = label(from);
    const db::Label& b = label(to);
    req.starts.push_back(StartTerm{{a.rect.x0, a.rect.y0}, route_layer_for(style, a.type)});
    req.dests.push_back(DestArea{b.rect, route_layer_for(style, b.type)});
    req.layout.root = editor.edit_cell;
    req.layout.technology = editor.technology.get();
    req.controls.magic_compat = project.compat.magic_compat;
    return req;
  }

  /// The paint of the edit cell: type long name -> sorted rectangles on the
  /// type's home plane (what a `.mag` file lists, labels and checkpaint
  /// aside), the magnet, fence and rotate planes included.
  [[nodiscard]] std::map<std::string, std::vector<db::Rect>> paint() const {
    std::map<std::string, std::vector<db::Rect>> out;
    const tech::Technology& t = technology();
    const db::CellDef& def = *editor.edit_cell;
    for (std::size_t p = tech::kPlaneMHint; p < def.plane_count(); ++p) {
      const auto plane = static_cast<tech::PlaneId>(p);
      def.plane(plane).enumerate(db::whole_plane(), tech::TypeMask::all(), [&](const db::TileView& v) {
        if (v.type != tech::kSpace && t.home_plane(v.type) == plane) {
          out[std::string(t.type_name(v.type))].push_back(v.area);
        }
        return true;
      });
    }
    for (auto& [name, rects] : out) {
      std::sort(rects.begin(), rects.end(), [](const db::Rect& x, const db::Rect& y) {
        return std::tie(x.x0, x.y0, x.x1, x.y1) < std::tie(y.x0, y.y0, y.x1, y.y1);
      });
    }
    return out;
  }
};

/// The paint sections of `.mag` text, as MazeSession::paint() lists them.
inline std::map<std::string, std::vector<db::Rect>> mag_paint(const std::string& text) {
  std::map<std::string, std::vector<db::Rect>> out;
  std::istringstream in(text);
  std::string line;
  std::string section;
  while (std::getline(in, line)) {
    if (line.rfind("<< ", 0) == 0) {
      section = line.substr(3, line.size() - 6);
      continue;
    }
    if (section.empty() || section == "checkpaint" || section == "labels" || line.rfind("rect ", 0) != 0) {
      continue;
    }
    std::istringstream r(line.substr(5));
    db::Rect rect;
    r >> rect.x0 >> rect.y0 >> rect.x1 >> rect.y1;
    out[section].push_back(rect);
  }
  for (auto& [name, rects] : out) {
    std::sort(rects.begin(), rects.end(), [](const db::Rect& x, const db::Rect& y) {
      return std::tie(x.x0, x.y0, x.x1, x.y1) < std::tie(y.x0, y.y0, y.x1, y.y1);
    });
  }
  return out;
}

inline std::string describe(const std::map<std::string, std::vector<db::Rect>>& paint) {
  std::ostringstream s;
  for (const auto& [name, rects] : paint) {
    s << name << ":";
    for (const db::Rect& r : rects) {
      s << " (" << r.x0 << "," << r.y0 << "," << r.x1 << "," << r.y1 << ")";
    }
    s << "\n";
  }
  return s.str();
}

}  // namespace hefesto::route::maze::test

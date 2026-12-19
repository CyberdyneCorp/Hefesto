// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Cross-probe highlights of the LVS result browser (capability lvs-command
// "Cross-probing"; ui-feedback-and-highlights "Highlight layer and
// clients"; schematic-simulation-integration "Schematic to layout
// cross-probing"; openspec/changes/m9-lvs-simulation design D16, D23,
// tasks.md 17.2). The browser cross-probes through the same command as
// scripts: `lvs probe net|device|pin <circuit> <name> [<cell>]` resolves the
// object and its matched partner and leaves their places in
// lvs::Session::probe (hefesto/lvs/cmd/probe.hpp, LVSCMD); the desktop draws
// them:
//
//   - lvs_probe_command: the command line of a browser row;
//   - lvs_probe_areas: the layout paint of the probe's layout places under
//     the shown root: a net's connected paint (hierarchical connectivity
//     search from its point, on its tile type when known), a device's tile
//     region (its type connected to itself), in root coordinates. A place
//     that starts in another cell than the shown root (a subcell pair) is
//     counted as not shown;
//   - LvsLayoutHighlight: the highlight client `lvs-probe` on the M2
//     highlight layer, drawn over the windows showing the probed root, and
//     the bounding box the view zooms to (lvs_zoom_command);
//   - schematic_probe_lines: the `schematic hilight` lines that show a
//     schematic place in the Schematic tab.
//
// Toolkit-free and unit-tested.
//
// Owner: SHELL (M9 R9, task 17.2).

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/db/transform.hpp"
#include "hefesto/lvs/cmd/probe.hpp"
#include "hefesto/netlist/name_map.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/view/highlights.hpp"

namespace hefesto::schem {
struct Document;
}

namespace hefesto::shell {

inline constexpr std::string_view kLvsProbeClearCommand = "lvs probe clear";
/// The name of the probe's client on the highlight layer.
inline constexpr std::string_view kLvsProbeClient = "lvs-probe";
/// The most tiles one probe highlights (a supply net of a large block);
/// the rest are dropped and the probe says so.
inline constexpr std::size_t kMaxProbeAreas = 65536;

/// `lvs probe net 1 /x1/n3`, with ` <cell>` when the object belongs to a
/// subcell pair (`cell` empty: the top pair). Each argument is one word.
[[nodiscard]] std::string lvs_probe_command(lvs::ObjectRef::Kind kind, int circuit, std::string_view name,
                                            std::string_view cell = {});

/// The view's zoom to `area` (root coordinates): `box values <x0>i <y0>i
/// <x1>i <y1>i; findbox zoom` (internal units, as the DRC browser).
[[nodiscard]] std::string lvs_zoom_command(const db::Rect& area);

/// The transform from the innermost cell of `use_path` to `root`; nullopt
/// when a use is missing. An element name (`x1[2,0]`, `x1[3]`) selects that
/// element of an array.
[[nodiscard]] std::optional<db::Transform> use_path_transform(const db::CellDef& root,
                                                              const std::vector<std::string>& use_path);

struct LvsProbeAreas {
  std::vector<db::Rect> areas;  // root coordinates
  bool truncated = false;       // more than kMaxProbeAreas tiles
  std::size_t unresolved = 0;   // places not under `root` or whose paint was not found
};

/// The paint of `places` under `root` (the caller holds the database lock).
/// A place with an empty cell starts at the run's top layout cell `top`
/// (ProbeResult::layout_top), so it is not drawn on another root; an empty
/// `top` accepts any root.
[[nodiscard]] LvsProbeAreas lvs_probe_areas(const db::CellDef& root, const tech::Technology& tech,
                                            lvs::ObjectRef::Kind kind, const std::vector<lvs::LayoutRef>& places,
                                            bool magic_compat, std::string_view top = {});

/// The union of `areas`; nullopt when empty.
[[nodiscard]] std::optional<db::Rect> bounding_box(const std::vector<db::Rect>& areas);

/// The probe's highlights: the areas of one root, drawn by the client
/// returned by client() (it shares the state, so it may outlive this).
class LvsLayoutHighlight {
 public:
  LvsLayoutHighlight();

  /// Replaces the highlights; returns the area to redraw (old and new).
  std::optional<db::Rect> set(const db::CellDef* root, std::vector<db::Rect> areas);
  /// Clears them; returns the area to redraw.
  std::optional<db::Rect> clear();
  [[nodiscard]] const db::CellDef* root() const noexcept;
  [[nodiscard]] const std::vector<db::Rect>& areas() const noexcept;
  [[nodiscard]] std::optional<db::Rect> bbox() const;

  /// The highlight client: outline items (style 6, outline highlights) over
  /// the areas that touch the redraw area, in windows showing root().
  [[nodiscard]] view::HighlightClient client() const;
  /// Registers client() as `lvs-probe` on `layer` (false when full or taken).
  bool install(view::HighlightLayer& layer) const;

 private:
  struct State {
    const db::CellDef* root = nullptr;
    std::vector<db::Rect> areas;
  };
  std::shared_ptr<State> state_;
};

/// The lines that show `ref` in the Schematic tab: `schematic hilight
/// clear`, then `schematic hilight wire <index>` or `schematic hilight
/// instance <name>` (the instance's `name` attribute in `document`). Empty
/// when the object is not in `document`.
[[nodiscard]] std::vector<std::string> schematic_probe_lines(const netlist::SchematicRef& ref,
                                                             const schem::Document& document);

/// True when `ref` is an object of the document saved at `document_path`:
/// the two paths are equal once lexically normalised (a file name alone
/// would take `b/inv.sch` for `a/inv.sch`).
[[nodiscard]] bool same_schematic(const netlist::SchematicRef& ref, const platform::Path& document_path);

/// M9 R10: `schematic open <file>` for a probed place in another schematic
/// than `active_path` (the Schematic tab's document; empty: none), so the
/// tab descends to that file before it is highlighted; nullopt when the
/// place is in the active document or names no file.
[[nodiscard]] std::optional<std::string> schematic_open_line(const netlist::SchematicRef& ref,
                                                             const platform::Path& active_path);

}  // namespace hefesto::shell

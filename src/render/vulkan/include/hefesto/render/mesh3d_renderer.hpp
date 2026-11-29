// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Mesh3dRenderer (view-3d "Viewing transform and shading", "Platform
// mechanism of the 3D view"; hefesto-rendering, 3D use;
// openspec/changes/m10-3d-view/design.md D8, D11; Q-MISC-77 fix).
//
// The only way the desktop (and, in M14, the iPadOS app) reaches the 3D
// renderer; it names no Vulkan type, so a Metal backend implements the same
// interface. The Vulkan implementation renders offscreen on Raven's device
// into an OffscreenTarget (an sRGB color image shown through a UNORM view,
// D32_SFLOAT depth, an R32_UINT pick-id image; double-buffered, resized from
// the viewport's resize callback) and the viewport shows the color image in
// texture mode. Instanced rectangle, side-segment and triangle pipelines;
// z from h, t and s_z in the shader; back-face culling; depth test
// LESS_OR_EQUAL in style-table order (the last style wins on coplanar
// faces, Q-MISC-77), the scene drawn mirrored in z so the viewer is on the
// side of the higher layers in projection and depth alike (R1, Q-MISC-81;
// Q-MISC-84); the board's flat per-face shading in both magic-compat modes
// (Q-MISC-84, mesh3d_shading.hpp); MSAA 4x at level >= 1. Redraws on
// demand only. Round 5 (SECTION): an optional vertical clipping plane for
// cross-sections (DrawParams::section_plane) and the board's substrate
// slab (DrawParams::substrate), both off unless the caller sets them.
// Round 6: on coplanar faces the later layer in stack order wins at every
// pixel (a per-layer, slope-scaled depth bias, coplanar_bias, task 17.5), and an
// optional net overlay (DrawParams::net_overlay, task 10.4) is drawn over
// the mask geometry. Round 7 (phase 3, task 15.1, design D16): the
// parasitic and field overlays' passes: a heat map of coloured prisms
// (DrawParams::heat_prisms, heat_alpha, dim_base) and screen-space edges
// (overlay_edges, edge_width_px), with project_to_window() for SHELL's 2D
// value labels.
//
// Owner: SCAFFOLD (this header, M10 task 2.3, interface only); RENDER3D
// implements it in src/render/vulkan/src/mesh3d_*.cpp (design D3, section 5):
// render::VulkanMesh3dRenderer (mesh3d_vulkan_renderer.hpp), with the pick
// ids of mesh3d_pick.hpp and the colors and lighting of mesh3d_shading.hpp.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "hefesto/display/styles.hpp"
#include "hefesto/render/mesh3d_shading.hpp"
#include "hefesto/view3d/camera/view_state.hpp"
#include "hefesto/view3d/mesh/mesh_model.hpp"
#include "hefesto/view3d/pick/pick.hpp"
#include "hefesto/view3d/stack/layer_stack.hpp"
#include "hefesto/view3d/stack/substrate.hpp"

namespace hefesto::render {

/// The offscreen images one frame draws into. Created and resized by the
/// backend; the shell passes it back on every draw and shows its color
/// image (backend-specific handle behind the interface).
class OffscreenTarget {
 public:
  OffscreenTarget() = default;
  OffscreenTarget(const OffscreenTarget&) = delete;
  OffscreenTarget& operator=(const OffscreenTarget&) = delete;
  virtual ~OffscreenTarget() = default;

  /// The size in pixels.
  [[nodiscard]] virtual int width() const noexcept = 0;
  [[nodiscard]] virtual int height() const noexcept = 0;
  /// Resizes every image (the viewport's resize callback).
  virtual void resize(int width, int height) = 0;
};

/// A vertical clipping plane x = position or y = position (M10 round 5,
/// cross-sections; design D10 "an optional clipping plane in the 3D
/// view"): fragments on the removed side are discarded in every pass
/// (opaque, transparent, pick and depth, and the substrate slab), so the
/// pick and depth images agree with the picture. The cut faces are not
/// capped: the inside of a prism the plane cuts is open, and what lies
/// behind it shows through. `position` is in root coordinates, as the
/// mesh and view3d::Segment (DrawParams::xy_scale applies to it as to the
/// mesh); points on the plane are kept.
struct SectionPlane {
  enum class Axis : std::uint8_t { x, y };
  Axis axis = Axis::x;
  double position = 0.0;
  /// Keep x (or y) >= position; false: keep x (or y) <= position.
  bool keep_greater = true;

  friend bool operator==(const SectionPlane&, const SectionPlane&) = default;
};

/// One prism of the net overlay (task 10.4, design D10: a layout net drawn
/// over mask-layer geometry; view3d::NetOverlayPrism has the same fields).
/// x and y are in the mesh's units, as the instances of the uploaded
/// MeshModel (DrawParams::xy_scale applies to them as to the mesh),
/// relative to DrawParams::overlay_origin (as a chunk's instances are to
/// its origin, so float32 keeps a net's precision far out on a large die);
/// z_bottom and z_top are stack draw heights, as h and h + t of a layer
/// (LayerStack::draw_height): the renderer scales them by s_z and mirrors z
/// as for the layers. Corners in either order; z_top below z_bottom is
/// swapped; a prism with a non-finite field is skipped.
struct OverlayPrism {
  float x0, y0, x1, y1;
  float z_bottom, z_top;

  friend bool operator==(const OverlayPrism&, const OverlayPrism&) = default;
};

/// The faces the renderer draws for DrawParams::net_overlay: for each z
/// range (prisms with equal z_bottom and z_top), the union of its prisms'
/// rectangles as disjoint top rectangles (`tops`, corners ordered) and the
/// side faces on the union's boundary only (`sides`, the outside on the
/// right of (x0, y0) -> (x1, y1)), so prisms that overlap or abut (the
/// merged strips of a net on several layers) blend once where they are
/// seen, with no seam on a shared edge. Prisms with a non-finite field or
/// an empty rectangle are left out. Vulkan-free (tests, other backends).
/// The work grows with the slabs of distinct x times the prisms crossing
/// each, not with all prisms per slab, and is bounded (the standing
/// crafted-input limit rule of 2026-11-25): the first kMaxOverlayPrisms
/// prisms are read, at most kMaxOverlayWork interval visits are spent and
/// kMaxOverlayFaces faces (tops and sides) emitted; `truncated` is set
/// when a limit cut the overlay.
inline constexpr std::size_t kMaxOverlayPrisms = 65536;
inline constexpr std::size_t kMaxOverlayWork = std::size_t{1} << 24U;
inline constexpr std::size_t kMaxOverlayFaces = std::size_t{1} << 20U;
struct OverlayFaces {
  struct Side {
    float x0, y0, x1, y1;
    float z_bottom, z_top;

    friend bool operator==(const Side&, const Side&) = default;
  };
  std::vector<OverlayPrism> tops;
  std::vector<Side> sides;
  bool truncated = false;
};
[[nodiscard]] OverlayFaces overlay_faces(std::span<const OverlayPrism> prisms);

/// One prism of a heat map (task 15.1, design D16: a net, node or element
/// coloured by its dataset value; view3d::overlay::ColoredPrism has the same
/// fields plus its value). x, y, z_bottom and z_top as OverlayPrism (mesh
/// units relative to DrawParams::overlay_origin, xy_scale applied as to the
/// mesh; stack draw heights scaled by s_z and z-mirrored as the layers).
/// `rgb`: its colour, display (sRGB-encoded) values. Corners in either
/// order; z_top below z_bottom is swapped; a prism with a non-finite field
/// is skipped.
struct ColoredPrism {
  float x0, y0, x1, y1;
  float z_bottom, z_top;
  std::array<std::uint8_t, 3> rgb;

  friend bool operator==(const ColoredPrism&, const ColoredPrism&) = default;
};

/// One segment of the edge overlay (task 15.1: a resistance network edge,
/// a coupling marker; view3d::overlay::OverlayEdge has the same fields plus
/// its value and label). Endpoints in the units of ColoredPrism (x and y
/// relative to DrawParams::overlay_origin, z a stack draw height). `rgb`:
/// its colour, display values. An edge with a non-finite field is skipped;
/// a zero-length edge (or one seen end on) is drawn as a square dot of the
/// line width.
struct OverlayEdge {
  float x0, y0, z0, x1, y1, z1;
  std::array<std::uint8_t, 3> rgb;

  friend bool operator==(const OverlayEdge&, const OverlayEdge&) = default;
};

/// The crafted-input limits of the heat and edge overlays (the standing
/// rule of 2026-11-25): the first kMaxHeatPrisms prisms and kMaxOverlayEdges
/// edges are drawn, the rest dropped (VulkanMesh3dRenderer::heat_truncated,
/// edges_truncated). 2^20 each: 28 MiB of instance data apiece.
inline constexpr std::size_t kMaxHeatPrisms = std::size_t{1} << 20U;
inline constexpr std::size_t kMaxOverlayEdges = std::size_t{1} << 20U;

/// DrawParams::edge_width_px's default and range (a value outside is
/// clamped; a non-finite one draws at the default).
inline constexpr float kDefaultEdgeWidthPx = 2.0F;
inline constexpr float kMinEdgeWidthPx = 0.5F;
inline constexpr float kMaxEdgeWidthPx = 32.0F;

/// Everything a frame needs besides the view state and the mesh.
/// Layers past the end of `hidden` are visible, past the end of `alpha`
/// opaque. A layer with alpha < 1 is drawn in the transparency pass (after
/// the opaque layers, depth-tested without depth writes, chunks back to
/// front) and writes no pick id, so a click picks what is behind it; alpha
/// <= 0 hides the layer.
struct DrawParams {
  view3d::ProjectionParams projection;
  int level = 1;                                 // `level`: MSAA 4x at level >= 1
  const view3d::LayerStack* stack = nullptr;     // h, t of layers missing from MeshModel::layer_heights
  const display::StyleSet* styles = nullptr;     // layer colors and the default background (mesh3d_shading.hpp)
  /// The clear color, display (sRGB-encoded) values 0..1; unset: the
  /// transparent style's color, background_color(styles). The desktop tab
  /// passes its theme token (Q-MISC-84).
  std::optional<std::array<float, 3>> background;
  /// The shading (Q-MISC-84: the board look in both magic-compat modes; the
  /// stack's magic_compat no longer chooses it).
  Lighting lighting = Lighting::board;
  std::vector<bool> hidden;                      // per stack layer
  std::vector<float> alpha;                      // per stack layer; empty = opaque (transparency pass)
  const view3d::HighlightSet* highlight = nullptr;  // drawn highlighted, the rest dimmed
  /// Multiplies x and y of every instance (root coordinates) before the
  /// view transform; z is unchanged. Mask-layer mode in P1 draws the layout
  /// mesh with view3d::Scene::xy_factor (task 9.1). A value that is not a
  /// positive finite number draws at 1.
  float xy_scale = 1.0F;
  /// The cross-section's clipping plane; unset: nothing is clipped.
  std::optional<SectionPlane> section_plane;
  /// The board's substrate slab (view3d::substrate_slab; Q-MISC-84/85,
  /// task 16.11), drawn in the opaque pass with depth writes and pick id
  /// view3d::kNoPick (a click on it picks nothing), shaded per face like
  /// the layers, never dimmed by a highlight. Unset (the default, script
  /// and hefesto-cli windows): no slab. Only the desktop tab sets it.
  std::optional<view3d::SubstrateSlab> substrate;
  /// The net overlay (task 10.4): prisms drawn after the opaque and ghost
  /// passes over everything the frame drew (no depth test, no depth
  /// write), in `overlay_color` with board shading per face, blended at
  /// kOverlayAlpha; no pick id (a click picks the mask geometry under it);
  /// clipped by `section_plane`; never dimmed by `highlight`. The caller
  /// keeps the prisms alive for the draw call. Empty (the default): nothing
  /// drawn and no overlay pipeline created. Drawn as overlay_faces(): the
  /// union of the prisms of each z range blends once where it is seen (back
  /// faces culled); prisms of different z ranges that overlap on the screen
  /// blend once each. The renderer computes the faces once per change of
  /// the prisms (or of the layer entries before them), not per frame.
  std::span<const OverlayPrism> net_overlay;
  /// The point (mesh units, x and y) the overlay's prisms are relative to.
  std::array<double, 2> overlay_origin{0.0, 0.0};
  /// The overlay's colour, display (sRGB-encoded) values 0..1.
  std::array<float, 3> overlay_color = kOverlayColor;
  /// The heat map (task 15.1, design D16; view3d::overlay::ColoredPrism):
  /// whole prisms (top, bottom and four sides, back faces culled), each in
  /// its own colour with board shading per face, drawn after the opaque
  /// layers with the depth test, as one more layer of the coplanar rule: on
  /// a face coplanar with a mesh face the heat prism wins at every pixel
  /// (its depth bias is one ordinal past the last drawn layer's). At
  /// heat_alpha 1 opaque with depth writes (in the colour and the depth
  /// image), drawn before the ghosted layers; below 1 blended in the order
  /// given, without depth writes, after them. Clipped by `section_plane`;
  /// no pick id (a click picks the mesh geometry under the prism, the
  /// net's own). Relative to `overlay_origin`. Empty (the default): nothing
  /// drawn and no heat pipeline created. Kept by the caller for the draw.
  std::span<const ColoredPrism> heat_prisms;
  /// The heat map's opacity, 0..1 (the reliability overlays' 0-100 %
  /// opacity); 0 draws no heat map; a non-finite value draws at 1.
  float heat_alpha = 1.0F;
  /// Draws the mesh dimmed, as the highlight dimming does (the layers'
  /// colours times 0.35; the substrate slab is never dimmed), so a heat map
  /// reads over it. With a `highlight` the highlighted geometry stays lit.
  bool dim_base = false;
  /// The edge overlay (task 15.1; view3d::overlay::OverlayEdge):
  /// segments of `edge_width_px` pixels on the screen (square caps), each
  /// in its own colour, unshaded, drawn last in the colour pass on top of
  /// everything (no depth test, no depth write; as the net overlay, so a
  /// resistance network under upper metal stays readable in the top view),
  /// clipped by `section_plane`, no pick id, multisampled at level >= 1.
  /// Value labels are SHELL's, in 2D, placed with project_to_window().
  /// Relative to `overlay_origin`. Empty: nothing drawn, no edge pipeline.
  std::span<const OverlayEdge> overlay_edges;
  float edge_width_px = kDefaultEdgeWidthPx;
};

/// A point of the frame in window pixels: x from the left and y from the
/// top, (0, 0) the top-left corner of the top-left pixel; `depth` the
/// Vulkan depth (0 near, 1 far) before any depth bias.
struct WindowPoint {
  double x = 0.0;
  double y = 0.0;
  double depth = 0.0;
};

/// Where the renderer draws the point (x, y, z) in a `width_px` x
/// `height_px` frame of `view` with `params` (its projection, xy_scale and
/// overlay_origin): x and y in the units of OverlayEdge (mesh units
/// relative to params.overlay_origin), z a stack draw height (scaled by
/// view.scale_z and z-mirrored as the layers). The same matrices as the
/// frame, so SHELL places the overlay's 2D value labels with it. Nullopt
/// for a non-positive size, a non-finite input or result, or a point behind
/// the eye (perspective). Vulkan-free.
[[nodiscard]] std::optional<WindowPoint> project_to_window(const view3d::ViewState& view, const DrawParams& params,
                                                           int width_px, int height_px, double x, double y,
                                                           double z);

class Mesh3dRenderer {
 public:
  Mesh3dRenderer() = default;
  Mesh3dRenderer(const Mesh3dRenderer&) = delete;
  Mesh3dRenderer& operator=(const Mesh3dRenderer&) = delete;
  virtual ~Mesh3dRenderer() = default;

  /// Uploads the chunks of `mesh` whose version changed since the last
  /// upload; drops chunks no longer present.
  virtual void upload(const view3d::MeshModel& mesh) = 0;
  /// Draws the uploaded mesh into `target`.
  virtual void draw(const view3d::ViewState& view, const DrawParams& params, OffscreenTarget& target) = 0;
  /// The pick id at pixel (x, y) of the last frame, x from the left and y
  /// from the top (view3d::kNoPick for the background, outside the frame or
  /// before the first frame).
  [[nodiscard]] virtual view3d::PickId read_pick(int x, int y) = 0;
};

}  // namespace hefesto::render

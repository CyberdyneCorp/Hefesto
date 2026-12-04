// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The halo overlay (board docs/design/mockups/DigitalBlocks.dc.html pin 11;
// openspec/changes/m10-digital-flow task 7.3, design D7, D14; capability
// digital-flow-mixed-signal, requirement "Placement halo and keep-out":
// "Hefesto SHALL show the halo as an outline around each instance's
// bounding box"). The core supplies the outlines through a provider (the
// PLACE workstream's halo geometry of the edit cell's block instances);
// the canvas asks halo_overlay_pixels() (canvas_overlay.cpp) for the
// dashed ember rectangles to draw when Digital > Show Halo is on. The
// intrusion warning itself is a DRC finding (hook H5), not drawn here.
//
// Toolkit-free and unit-tested. Owner: SHELL.

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/render/camera.hpp"
#include "hefesto/shell/canvas_overlay.hpp"

namespace hefesto::shell::digital {

/// One block instance's halo in the window's root coordinates (internal units).
struct HaloOutline {
  std::string instance;
  db::Rect bbox;  // the instance's bounding box
  db::Rect halo;  // bbox grown by the halo on each side
};

using HaloProvider = std::function<std::vector<HaloOutline>()>;

/// Registers the core's provider (empty: none); the overlay draws nothing without one.
void set_halo_provider(HaloProvider provider);
/// Digital > Show Halo.
void set_halo_shown(bool shown);
[[nodiscard]] bool halo_shown();

/// The outlines to draw now: none when hidden, without a provider, or for
/// a zero halo (halo == bbox).
[[nodiscard]] std::vector<HaloOutline> visible_halos();

/// One dashed outline on the canvas, in logical pixels.
struct HaloPixels {
  std::string instance;
  PixelRect rect;
};

/// The visible halos mapped through the camera (defined in canvas_overlay.cpp,
/// the canvas overlay's geometry).
[[nodiscard]] std::vector<HaloPixels> halo_overlay_pixels(const render::Camera& camera, double pixel_ratio);

}  // namespace hefesto::shell::digital

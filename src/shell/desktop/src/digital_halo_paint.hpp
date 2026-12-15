// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The halo overlay's paint call (board docs/design/mockups/DigitalBlocks.dc.html
// pin 11; openspec/changes/m10-digital-flow task 7.3): the layout canvas's
// overlay draws the visible halos (digital_halo_overlay.hpp) as dashed
// outlines after the other canvas overlays. Desktop only. Owner: SHELL.

#pragma once

#include "hefesto/render/camera.hpp"
#include "hefesto/shell/theme_tokens.hpp"
#include "raven_ui.hpp"

namespace hefesto::shell::digital {

/// Draws the visible halos as dashed outlines (1 px, 4 on, 3 off) in `color`.
void paint_halo_overlay(ui::Painter& painter, const render::Camera& camera, double pixel_ratio, const Rgba& color);

}  // namespace hefesto::shell::digital

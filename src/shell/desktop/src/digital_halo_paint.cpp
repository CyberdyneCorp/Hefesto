// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The halo overlay's paint call (digital_halo_paint.hpp). Owner: SHELL.

#include "digital_halo_paint.hpp"

#include "hefesto/shell/digital_halo_overlay.hpp"

namespace hefesto::shell::digital {

void paint_halo_overlay(ui::Painter& painter, const render::Camera& camera, double pixel_ratio, const Rgba& color) {
  for (const HaloPixels& h : halo_overlay_pixels(camera, pixel_ratio)) {
    painter.dashed_rect(static_cast<float>(h.rect.x), static_cast<float>(h.rect.y), static_cast<float>(h.rect.w),
                        static_cast<float>(h.rect.h), 1.0F, 4.0F, 3.0F, color);
  }
}

}  // namespace hefesto::shell::digital

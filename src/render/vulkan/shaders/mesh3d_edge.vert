// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
#version 450
#extension GL_GOOGLE_include_directive : require

//
// Mesh3dRenderer edge overlay (DrawParams::overlay_edges, task 15.1): one
// segment per instance, drawn as a 4-vertex triangle strip: a quad of the
// line width in pixels around the projected segment, extended by half the
// width past each end (square caps; a segment seen end on is a square
// dot). Unlit, in its own colour; no pick id. For these draws the push
// constants' light holds the viewport (width px, height px, line width px).

#include "mesh3d_common.glsl"

layout(location = 0) in vec3 in_p0;     // x, y relative to the cache's origin; z a stack draw height
layout(location = 1) in vec3 in_p1;
layout(location = 2) in vec4 in_color;  // display RGB (R8G8B8A8_UNORM), a unused

void main() {
  int end = gl_VertexIndex >> 1;               // 0: p0, 1: p1
  float side = (gl_VertexIndex & 1) == 0 ? -1.0 : 1.0;
  vec3 local0 = vec3(in_p0.xy, -in_p0.z * frame.zscale.x);  // model z = -height * s_z
  vec3 local1 = vec3(in_p1.xy, -in_p1.z * frame.zscale.x);
  vec4 c0 = frame.mvp * vec4(local0, 1.0);
  vec4 c1 = frame.mvp * vec4(local1, 1.0);
  out_color = vec4(srgb_to_linear(clamp(in_color.rgb, 0.0, 1.0)), 1.0);
  out_pick = 0u;
  vec3 local = end == 0 ? local0 : local1;
  out_clip = dot(frame.clip.xy, local.xy) + frame.clip.z;
  if (c0.w <= 0.0 || c1.w <= 0.0) {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);  // behind the eye (perspective): a degenerate quad, nothing drawn
    return;
  }
  vec2 half_viewport = 0.5 * frame.light.xy;
  vec2 d = (c1.xy / c1.w - c0.xy / c0.w) * half_viewport;  // pixels
  float len = length(d);
  vec2 dir = len > 1e-6 ? d / len : vec2(1.0, 0.0);
  vec2 normal = vec2(-dir.y, dir.x);
  float half_width = 0.5 * frame.light.z;
  vec2 offset_px = half_width * (side * normal + (end == 0 ? -dir : dir));
  vec4 c = end == 0 ? c0 : c1;
  gl_Position = vec4(c.xy + offset_px / half_viewport * c.w, c.zw);
}

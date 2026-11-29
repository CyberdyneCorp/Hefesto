// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
#version 450
#extension GL_GOOGLE_include_directive : require

//
// Mesh3dRenderer heat map (DrawParams::heat_prisms, task 15.1): one prism
// per instance, drawn as a 36-vertex triangle list of its six faces, each
// counter-clockwise seen from outside in the model (as the layers' faces;
// the z mirror makes them the clockwise front faces), so back-face culling
// keeps the faces toward the viewer. Each prism in its own colour with the
// board shading per face; the alpha is the frame's heat_alpha (zscale.y);
// no pick id (the pipelines write none).

#include "mesh3d_common.glsl"

layout(location = 0) in vec4 in_rect;   // x0, y0, x1, y1 (relative to the cache's origin; ordered)
layout(location = 1) in vec2 in_z;      // z_bottom, z_top: stack draw heights (ordered)
layout(location = 2) in vec4 in_color;  // display RGB (R8G8B8A8_UNORM), a unused

// Each face's corners (0: min, 1: max per axis; z 0 is the model's min z,
// the prism's z_top end) counter-clockwise seen from outside, and its
// outward model normal.
const ivec3 kCorners[24] = ivec3[](
    ivec3(0, 0, 1), ivec3(1, 0, 1), ivec3(1, 1, 1), ivec3(0, 1, 1),   // +z (the z_bottom end)
    ivec3(0, 0, 0), ivec3(0, 1, 0), ivec3(1, 1, 0), ivec3(1, 0, 0),   // -z (the z_top end)
    ivec3(0, 0, 0), ivec3(1, 0, 0), ivec3(1, 0, 1), ivec3(0, 0, 1),   // -y
    ivec3(1, 1, 0), ivec3(0, 1, 0), ivec3(0, 1, 1), ivec3(1, 1, 1),   // +y
    ivec3(1, 0, 0), ivec3(1, 1, 0), ivec3(1, 1, 1), ivec3(1, 0, 1),   // +x
    ivec3(0, 1, 0), ivec3(0, 0, 0), ivec3(0, 0, 1), ivec3(0, 1, 1));  // -x
const vec3 kNormals[6] = vec3[](vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, -1.0), vec3(0.0, -1.0, 0.0),
                                vec3(0.0, 1.0, 0.0), vec3(1.0, 0.0, 0.0), vec3(-1.0, 0.0, 0.0));
// The two triangles of a face from its four corners.
const int kTriangles[6] = int[](0, 1, 2, 0, 2, 3);

void main() {
  int face = gl_VertexIndex / 6;
  ivec3 c = kCorners[face * 4 + kTriangles[gl_VertexIndex % 6]];
  // Model z = -height * s_z: the z_top end is the model's min z.
  float z_min = -in_z.y * frame.zscale.x;
  float z_max = -in_z.x * frame.zscale.x;
  vec3 local = vec3(c.x == 0 ? in_rect.x : in_rect.z, c.y == 0 ? in_rect.y : in_rect.w, c.z == 0 ? z_min : z_max);
  gl_Position = frame.mvp * vec4(local, 1.0);
  vec3 lit = clamp(in_color.rgb * light(kNormals[face]), 0.0, 1.0);
  out_color = vec4(srgb_to_linear(lit), frame.zscale.y);
  out_pick = 0u;
  out_clip = dot(frame.clip.xy, local.xy) + frame.clip.z;
}

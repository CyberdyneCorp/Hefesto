// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Vulkan objects of VulkanMesh3dRenderer that do not depend on the mesh
// (private to hefesto_render_vk): the GPU instance and layer layouts the
// shaders read (shaders/mesh3d_common.glsl), the pipelines of every kind and
// pass, the multisampled color pass and its images. Owner: RENDER3D.

#pragma once

#include <vulkan/vulkan.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <tuple>

namespace hefesto::render::mesh3d {

/// The instanced pipelines: the mesh's three (kKindCount, the table) and
/// the heat map's and edge overlay's (task 15.1; built apart, on first use).
enum class Kind : std::uint8_t { rect, side, triangle, heat, edge };
inline constexpr std::size_t kKindCount = 3;

/// The passes a pipeline is built for.
enum class Variant : std::uint8_t {
  opaque,            // target pass: color and pick, depth writes
  transparent,       // target pass: blended color, no pick, no depth writes
  pick,              // target pass at level >= 1: pick and depth only
  msaa_opaque,       // multisampled color pass: color, depth writes
  msaa_transparent,  // multisampled color pass: blended color, no depth writes
  overlay,           // target pass: blended color, no pick, no depth test or writes (rect and side only)
  msaa_overlay,      // multisampled color pass: the same
  heat,              // target pass: color and depth writes, no pick (heat map at alpha 1)
  heat_blended,      // target pass: blended color, depth test, no depth writes, no pick
  heat_depth,        // target pass at level >= 1: depth writes only (the depth image of an opaque heat map)
  msaa_heat,         // multisampled color pass: color and depth writes
  msaa_heat_blended, // multisampled color pass: blended color, no depth writes
  edge,              // target pass: color only, no depth test or writes, no pick
  msaa_edge,         // multisampled color pass: the same
};
/// The table's variants; the overlay's are built apart, on first use.
inline constexpr std::size_t kVariantCount = 5;

inline constexpr VkSampleCountFlagBits kMsaaSamples = VK_SAMPLE_COUNT_4_BIT;

/// Instance layouts (std430-free vertex input; 4-byte fields only).
struct GpuRect {
  float x0, y0, x1, y1;
  std::uint32_t layer;
  std::uint32_t pick;  // chunk-local pick index
};
struct GpuSide {
  float x0, y0, x1, y1;
  std::uint32_t layer_flags;  // layer | side_flag bits << 16
  float height, thickness;
  std::uint32_t pick;
};
struct GpuTriangle {
  float x0, y0, x1, y1, x2, y2;
  std::uint32_t layer;
  float height, thickness;
  std::uint32_t pick;
};
/// A heat-map prism (render::ColoredPrism relative to its cache's origin,
/// corners and z ordered): rgba is R8G8B8A8 (display values, alpha unused).
struct GpuHeat {
  float x0, y0, x1, y1;
  float z_bottom, z_top;  // stack draw heights
  std::uint32_t rgba;
};
/// An overlay edge (render::OverlayEdge relative to its cache's origin).
struct GpuEdge {
  float x0, y0, z0, x1, y1, z1;  // z: stack draw heights
  std::uint32_t rgba;
};

/// One entry of the layer storage buffer (std430).
struct GpuLayer {
  std::array<float, 4> color;  // display RGB, alpha
  std::array<float, 4> zinfo;  // h, t, 0, 0
};

/// The push constants of every draw (vertex stage).
struct FramePush {
  std::array<float, 16> mvp;
  /// The board light (unit, displayed scene); ambient. The edge overlay
  /// is unlit and reads its viewport instead: width px, height px, the
  /// line width px, 0.
  std::array<float, 4> light;
  std::array<float, 4> zscale;         // s_z; the heat map's alpha (heat pipelines only); 0; 0
  std::array<std::uint32_t, 4> params;  // pick base; lighting; highlight active; 0
  /// The section plane (DrawParams::section_plane) in chunk-local
  /// coordinates: a fragment is kept when clip.x * x + clip.y * y + clip.z
  /// >= 0 (read only by the clipped pipelines); w unused.
  std::array<float, 4> clip;
};
static_assert(sizeof(FramePush) == 128);  // the 128 bytes every device offers

/// Vertices per instance of each kind, drawn as one triangle strip: the
/// face of a rectangle or a triangle toward the viewer (the shader picks
/// the top or the bottom face), a side face's quad.
[[nodiscard]] constexpr std::uint32_t vertices_per_instance(Kind kind) noexcept {
  switch (kind) {
    case Kind::triangle:
      return 3U;
    case Kind::heat:
      return 36U;  // six faces of two triangles (a triangle list; culling keeps the visible ones)
    default:
      return 4U;
  }
}

/// Shader modules, layouts, the multisampled pass and every pipeline.
class Pipelines {
 public:
  /// `target_pass`: VulkanOffscreenTarget's render pass (color, pick, depth).
  Pipelines(VkPhysicalDevice physical, VkDevice device, VkRenderPass target_pass);
  ~Pipelines();
  Pipelines(const Pipelines&) = delete;
  Pipelines& operator=(const Pipelines&) = delete;

  /// VK_NULL_HANDLE for the msaa variants when the device lacks 4x MSAA.
  /// `clipped`: the variant whose fragment shader discards the fragments
  /// on the removed side of the section plane (specialization constant 0);
  /// VK_NULL_HANDLE until ensure_clipped() made them.
  [[nodiscard]] VkPipeline get(Kind kind, Variant variant, bool clipped = false) const noexcept;
  /// Builds the clipped variants on the first frame with a section plane,
  /// so a view that never clips pays neither their creation nor a discard.
  void ensure_clipped();
  /// The net overlay's pipeline of `kind` (rect or side) for the target
  /// pass or (`msaa`) the multisampled pass, unclipped or clipped;
  /// VK_NULL_HANDLE until ensure_overlay(clipped) made it (and for `msaa`
  /// without 4x MSAA).
  [[nodiscard]] VkPipeline overlay(Kind kind, bool msaa, bool clipped) const noexcept;
  /// Builds the overlay's pipelines of one clip state on the first frame
  /// that needs them, so a view without an overlay pays nothing.
  void ensure_overlay(bool clipped);
  /// The heat map's and edge overlay's pipelines (Kind::heat with the heat
  /// variants, Kind::edge with edge and msaa_edge): built by ensure_lazy on
  /// the first frame that draws them; VK_NULL_HANDLE before (and for an
  /// msaa variant without 4x MSAA).
  [[nodiscard]] VkPipeline lazy(Kind kind, Variant variant, bool clipped) const noexcept;
  void ensure_lazy(Kind kind, Variant variant, bool clipped);
  /// Whether any pipeline of `kind` (heat or edge) was built.
  [[nodiscard]] bool lazy_built(Kind kind) const noexcept;
  [[nodiscard]] VkPipelineLayout layout() const noexcept { return layout_; }
  [[nodiscard]] VkDescriptorSetLayout set_layout() const noexcept { return set_layout_; }
  /// The multisampled color pass: 4x color and depth, resolved into the
  /// target's color image; VK_NULL_HANDLE without 4x MSAA.
  [[nodiscard]] VkRenderPass msaa_pass() const noexcept { return msaa_pass_; }
  [[nodiscard]] bool msaa() const noexcept { return msaa_pass_ != VK_NULL_HANDLE; }

 private:
  using Table = std::array<std::array<VkPipeline, kVariantCount>, kKindCount>;
  void create(VkRenderPass target_pass);
  void create_table(bool clipped, Table& out);
  void destroy_table(Table& table) noexcept;
  void destroy_overlay() noexcept;
  void destroy() noexcept;

  VkPhysicalDevice physical_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  std::array<VkShaderModule, kKindCount> vert_{};
  VkShaderModule frag_ = VK_NULL_HANDLE;
  VkShaderModule msaa_frag_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
  VkPipelineLayout layout_ = VK_NULL_HANDLE;
  VkRenderPass msaa_pass_ = VK_NULL_HANDLE;
  VkRenderPass target_pass_ = VK_NULL_HANDLE;
  Table pipelines_{};
  Table clipped_{};
  bool have_clipped_ = false;
  std::array<std::array<std::array<VkPipeline, 2>, 2>, 2> overlay_{};  // [clipped][msaa][rect, side]
  std::array<VkShaderModule, 2> lazy_vert_{};  // heat, edge (made with their first pipeline)
  std::map<std::tuple<Kind, Variant, bool>, VkPipeline> lazy_;
};

/// The multisampled color and depth images of one size (transient).
class MsaaImages {
 public:
  MsaaImages(VkPhysicalDevice physical, VkDevice device) : physical_(physical), device_(device) {}
  ~MsaaImages() { destroy(); }
  MsaaImages(const MsaaImages&) = delete;
  MsaaImages& operator=(const MsaaImages&) = delete;

  /// Recreates the images when the size differs.
  void ensure(int width, int height);
  [[nodiscard]] VkImageView color_view() const noexcept { return color_.view; }
  [[nodiscard]] VkImageView depth_view() const noexcept { return depth_.view; }

 private:
  struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
  };
  void create_image(VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect, Image& out);
  void destroy_image(Image& image) noexcept;
  void destroy() noexcept;

  VkPhysicalDevice physical_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  Image color_;
  Image depth_;
  int width_ = 0;
  int height_ = 0;
};

}  // namespace hefesto::render::mesh3d

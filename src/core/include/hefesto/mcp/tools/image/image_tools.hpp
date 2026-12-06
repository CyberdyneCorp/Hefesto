// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The image tools (capability agent-mcp-server "Image results", "Tool
// catalogue"; design D9; Q-AGENT-26; task 13.5): every result is one
// `image` block (base64 PNG, `image/png`) followed by a `text` block with
// the pixel size and the region in µm.
//
//   view_image    the GPU-free view export of hefesto-rendering ("View
//                 export to SVG and PNG"), headless included: the cell's
//                 scene over `region` (default: its bounding box), every
//                 instance expanded, `layers` (default: all), `width`
//                 pixels (default 1,024) and `height` (default: the
//                 region's aspect).
//   plot_image    `box values <region>; plot pnm <file> <width> [<layers>]`
//                 (capability plot-output), the PPM converted to PNG
//                 losslessly.
//   view3d_image  the 3D view rendered offscreen by the renderer the front
//                 end installed (set_view3d_renderer); none (headless):
//                 isError with MCP-TOOL-011.
//
// They are `read` tools; with `path` they also write the PNG there through
// the sandboxed file system, which needs the `edit` class (MCP-TOOL-004
// otherwise) and passes "Path sandboxing". At most 4,096 pixels per side
// and 16 MiB of PNG (MCP-LIMIT-007; nothing is rendered over the side
// limit, nothing returned or written over the size limit).
//
// Owner: RUN-RES (m11-agent-mcp-server round 2, task 13.5).

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::db {
class CellDef;
}
namespace hefesto::editor {
struct EditorState;
}
namespace hefesto::mcp::tools {
class Registry;
}
namespace hefesto::mcp::catalogue {
struct ToolSpec;
}

namespace hefesto::mcp::catalogue {
/// The image tools' specs (catalogue/image.cpp).
[[nodiscard]] std::vector<ToolSpec> image_specs();
}  // namespace hefesto::mcp::catalogue

namespace hefesto::mcp::image {

/// Renders `cell` as the 3D view shows it, offscreen, as PNG bytes of
/// `width` x `height` pixels.
using View3dRenderer =
    std::function<diag::Outcome<std::string>(editor::EditorState& editor, const db::CellDef& cell, int width,
                                             int height)>;

/// Installs the offscreen 3D renderer of this process (the desktop shell
/// does; empty: none, view3d_image answers MCP-TOOL-011).
void set_view3d_renderer(View3dRenderer renderer);

void register_image_tools(tools::Registry& registry);

}  // namespace hefesto::mcp::image

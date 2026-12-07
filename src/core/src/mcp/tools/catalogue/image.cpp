// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The image tools of the catalogue (design D9; Q-AGENT-26; task 13.5):
// `read` tools, `edit` when called with `path` (see image_tools.hpp).
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#include <string>
#include <vector>

#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/image/image_tools.hpp"

namespace hefesto::mcp::catalogue {

namespace {

constexpr int kMaxSide = 4'096;

std::string side() {
  return R"({"type":"integer","minimum":1,"maximum":)" + std::to_string(kMaxSide) + "}";
}

std::string image_output() {
  return schema::output(R"("width":{"type":"integer"},"height":{"type":"integer"},"region":)" + schema::rect_out() +
                        R"(,"bytes":{"type":"integer"},"path":)" + schema::str(kMaxPathLength));
}

ToolSpec image_spec(std::string name, std::string title, std::string description, std::string input,
                    std::vector<std::string> commands) {
  ToolSpec s;
  s.name = std::move(name);
  s.title = std::move(title);
  s.description = std::move(description);
  s.cls = "read";
  s.input_schema = std::move(input);
  s.output_schema = image_output();
  s.commands = std::move(commands);
  s.idempotent = true;
  return s;
}

const std::string kPathNote =
    " With `path` (project-relative) the PNG is also written there, which needs the edit class. At most 4,096 "
    "pixels per side and 16 MiB of PNG (MCP-LIMIT-007). Result: an image block, then the pixel size and region.";

ToolSpec view_image() {
  return image_spec(
      "view_image", "Image of the layout",
      "A PNG of `cell` (default: the cell shown in the layout window) over `region` (µm; default: its bounding box) "
      "drawn by the view export, without a GPU: every instance expanded, `layers` only when given, `width` pixels "
      "(default 1,024) and `height` (default: the region's aspect)." + kPathNote,
      schema::input(R"("cell":)" + schema::name() + R"(,"region":)" + schema::rect() + R"(,"layers":)" +
                    schema::layers() + R"(,"width":)" + side() + R"(,"height":)" + side() + R"(,"path":)" +
                    schema::str(kMaxPathLength)),
      {});
}

ToolSpec plot_image() {
  return image_spec(
      "plot_image", "Plot as an image",
      "Plots `region` (µm; default: the bounding box) of the cell shown in the layout window with `plot pnm` at "
      "`width` pixels (default 1,000) over `layers` (default: the plot style's), converted to PNG losslessly. "
      "Script: `box values <region>; plot pnm <file> <width> [<layers>]`." + kPathNote,
      schema::input(R"("cell":)" + schema::name() + R"(,"region":)" + schema::rect() + R"(,"layers":)" +
                    schema::layers() + R"(,"width":)" + side() + R"(,"path":)" + schema::str(kMaxPathLength)),
      {"box", "plot"});
}

ToolSpec view3d_image() {
  return image_spec(
      "view3d_image", "3D image of the layout",
      "A PNG of `cell` (default: the cell shown in the layout window) as the 3D view renders it offscreen, `width` "
      "by `height` pixels (default 1,024 by 768). Needs a 3D renderer in the session; without one (headless) the "
      "call fails with MCP-TOOL-011." + kPathNote,
      schema::input(R"("cell":)" + schema::name() + R"(,"width":)" + side() + R"(,"height":)" + side() +
                    R"(,"path":)" + schema::str(kMaxPathLength)),
      {});
}

}  // namespace

std::vector<ToolSpec> image_specs() {
  return {view_image(), plot_image(), view3d_image()};
}

}  // namespace hefesto::mcp::catalogue

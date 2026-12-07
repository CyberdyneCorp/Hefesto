// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The image tools (capability agent-mcp-server "Image results", "MCP input
// limits", "Tool classes and allowlist"; Q-AGENT-26; task 13.5):
// view_image against the view export, plot_image against `plot pnm`,
// view3d_image without a renderer, the `path` argument and the limits.
// Owner: RUN-RES (m11-agent-mcp-server round 2).

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "../parity/mcp_fixture.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/display/export/export.hpp"
#include "hefesto/display/scene.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/image/image_tools.hpp"
#include "hefesto/mcp/tools/image/png.hpp"

namespace {

using hefesto::mcp::Json;
using hefesto::mcp::test::has_code;
using hefesto::mcp::test::McpSession;
namespace codes = hefesto::mcp::codes;
namespace display = hefesto::display;
namespace image = hefesto::mcp::image;
namespace tools = hefesto::mcp::tools;

/// Cell `inv` with metal1 and metal2 over (0,0)-(4,2) µm.
void inv_cell(McpSession& s) {
  s.edit_new("inv");
  s.ok("box values 0 0 400 100; paint metal1; box values 0 100 400 200; paint metal2");
}

const tools::Content& image_block(const tools::ToolResult& r) {
  REQUIRE(r.content.size() >= 2);
  REQUIRE(r.content.front().kind == tools::Content::Kind::image);
  CHECK(r.content.front().mime_type == "image/png");
  CHECK(r.content[1].kind == tools::Content::Kind::text);
  return r.content.front();
}

/// The PNG the view export writes for `cell` over `region` at `w` x `h`.
std::string view_export(McpSession& s, const std::string& cell, const hefesto::db::Rect& region, int w, int h,
                        bool magic_compat) {
  const hefesto::db::CellDef* def = s.editor().cells.find(cell);
  REQUIRE(def != nullptr);
  auto styles = display::null_display_styles(s.files(), *s.editor().technology, s.editor().style_dirs, magic_compat);
  REQUIRE(styles.has_value());
  display::SceneOptions options;
  options.area = region;
  options.expanded = [](const hefesto::db::CellUse&) { return true; };
  options.magic_compat = magic_compat;
  auto scene = display::build_scene(*def, *s.editor().technology, *styles, s.editor().fonts, options);
  REQUIRE(scene.ok());
  display::ExportOptions e;
  e.width = w;
  e.height = h;
  e.view = hefesto::view::ViewMapping::fit(hefesto::view::ScreenRect{0, 0, w - 1, h - 1}, region);
  std::ostringstream out;
  REQUIRE(display::export_png(scene.value(), e, out).ok());
  return out.str();
}

}  // namespace

TEST_CASE("Headless view image", "[cap:agent-mcp-server][req:Image results]") {
  for (const bool compat : {true, false}) {
    McpSession s{compat};
    inv_cell(s);
    const tools::ToolResult r = s.ok_call("view_image", R"({"cell":"inv","width":512})");
    const tools::Content& png = image_block(r);
    const auto size = image::png_size(png.data);
    REQUIRE(size.has_value());
    CHECK(size->width == 512);
    CHECK(size->height == 256);  // the region's aspect, 4 x 2 µm
    CHECK(png.data == view_export(s, "inv", {0, 0, 400, 200}, 512, 256, compat));
    CHECK(r.content[1].text == "512 x 256 pixels, region 0 0 4 2 um");
    CHECK(r.structured["width"] == 512);
    CHECK(r.structured["region"] == Json::array({"0", "0", "4", "2"}));
  }
}

TEST_CASE("view_image of a region with layers", "[cap:agent-mcp-server][req:Image results]") {
  McpSession s;
  inv_cell(s);
  const tools::ToolResult r = s.ok_call("view_image", R"({"cell":"inv","region":[0,0,2,2],"width":64,"height":64,
                                                         "layers":["metal1"]})");
  const auto size = image::png_size(image_block(r).data);
  REQUIRE(size.has_value());
  CHECK(size->width == 64);
  CHECK(size->height == 64);
  auto unknown = s.call("view_image", R"({"cell":"inv","layers":["nosuch"]})");
  REQUIRE(unknown.ok());
  CHECK(has_code(unknown.value(), codes::kUnknownLayer));
}

TEST_CASE("Image size limits", "[cap:agent-mcp-server][req:MCP input limits]") {
  McpSession s;
  s.edit_new("tall");
  s.ok("box values 0 0 10 1000; paint metal1");
  // 4,096 wide at an aspect of 1:100 would be 409,600 high: refused, nothing rendered.
  auto tall = s.call("view_image", R"({"cell":"tall","width":4096})");
  REQUIRE(tall.ok());
  CHECK(tall.value().is_error);
  CHECK(has_code(tall.value(), codes::kImageTooLarge));
  // Over the side limit in the arguments: the schema refuses it.
  auto wide = s.call("view_image", R"({"cell":"tall","width":4097})");
  REQUIRE_FALSE(wide.ok());
  CHECK(wide.error().code == codes::kSchemaMismatch);
}

TEST_CASE("view_image with a path is an edit call", "[cap:agent-mcp-server][req:Tool classes and allowlist]") {
  McpSession s;
  inv_cell(s);
  auto denied = s.call("view_image", R"({"cell":"inv","width":32,"path":"inv.png"})", tools::Grant::read_only());
  REQUIRE(denied.ok());
  CHECK(denied.value().is_error);
  CHECK(has_code(denied.value(), codes::kClassNotGranted));
  CHECK_FALSE(s.files().exists("inv.png"));
  auto escape = s.call("view_image", R"({"cell":"inv","width":32,"path":"../inv.png"})");
  REQUIRE(escape.ok());
  CHECK(has_code(escape.value(), codes::kPathOutsideSandbox));
  const tools::ToolResult r = s.ok_call("view_image", R"({"cell":"inv","width":32,"path":"inv.png"})");
  auto written = s.files().read("inv.png");
  REQUIRE(written.ok());
  CHECK(written.value() == image_block(r).data);
  CHECK(r.structured["path"] == "inv.png");
}

TEST_CASE("No 3D renderer", "[cap:agent-mcp-server][req:Image results]") {
  McpSession s;
  inv_cell(s);
  image::set_view3d_renderer({});
  auto r = s.call("view3d_image", R"({"cell":"inv"})");
  REQUIRE(r.ok());
  CHECK(r.value().is_error);
  CHECK(has_code(r.value(), codes::kNo3dRenderer));
}

TEST_CASE("view3d_image through an installed renderer", "[cap:agent-mcp-server][req:Image results]") {
  McpSession s;
  inv_cell(s);
  image::Rgb pixel{2, 1, std::string{"\xff\x00\x00\x00\xff\x00", 6}};
  const std::string png = image::encode_png(pixel).value();
  image::set_view3d_renderer([&](hefesto::editor::EditorState&, const hefesto::db::CellDef& cell, int w, int h)
                                 -> hefesto::diag::Outcome<std::string> {
    CHECK(cell.name() == "inv");
    CHECK(w == 100);
    CHECK(h == 50);
    return png;
  });
  const tools::ToolResult r = s.ok_call("view3d_image", R"({"cell":"inv","width":100,"height":50})");
  image::set_view3d_renderer({});
  CHECK(image_block(r).data == png);
}

TEST_CASE("plot_image equals plot pnm converted to PNG", "[cap:agent-mcp-server][req:Image results]") {
  for (const bool compat : {true, false}) {
    McpSession s{compat};
    // The test technology with a pnm plot style (plot-output "PNM plot").
    std::string tech{hefesto::mcp::test::kTechText};
    tech += "\nplot\n  style pnm\nend\n";
    REQUIRE(s.files().write_atomic("/t/plot.tech", tech).ok());
    s.ok("tech load /t/plot.tech -noprompt");
    inv_cell(s);
    auto r = s.call("plot_image", R"({"width":200})");
    REQUIRE(r.ok());
    const std::filesystem::path ppm = std::filesystem::temp_directory_path() / "hefesto-mcp-plot-test.pnm";
    const auto expected = s.run("box values 0 0 400 200; plot pnm " + ppm.string() + " 200");
    INFO(compat);
    CHECK(r.value().is_error == !expected.ok());
    if (!r.value().is_error) {
      std::ifstream in{ppm, std::ios::binary};
      std::ostringstream data;
      data << in.rdbuf();
      const auto rgb = image::parse_ppm(data.str(), 4096);
      REQUIRE(rgb.has_value());
      CHECK(image_block(r.value()).data == image::encode_png(*rgb).value());
    }
    std::error_code ignored;
    std::filesystem::remove(ppm, ignored);
  }
}

TEST_CASE("PPM reading and PNG writing", "[cap:agent-mcp-server][req:Image results]") {
  const std::string ppm = std::string{"P6\n# comment\n2 1\n255\n"} + std::string{"\x01\x02\x03\x04\x05\x06", 6};
  const auto rgb = image::parse_ppm(ppm, 4096);
  REQUIRE(rgb.has_value());
  CHECK(rgb->width == 2);
  CHECK(rgb->height == 1);
  const auto png = image::encode_png(*rgb);
  REQUIRE(png.ok());
  const auto size = image::png_size(png.value());
  REQUIRE(size.has_value());
  CHECK(size->width == 2);
  // Malformed or over-limit inputs are refused, never read past their end.
  CHECK_FALSE(image::parse_ppm("P6\n2 1\n255\n\x01", 4096).has_value());
  CHECK_FALSE(image::parse_ppm("P6\n5000 1\n255\n", 4096).has_value());
  CHECK_FALSE(image::parse_ppm("P3\n1 1\n255\n1 2 3", 4096).has_value());
  CHECK_FALSE(image::parse_ppm("P6\n1 1\n65535\n", 4096).has_value());
  CHECK_FALSE(image::png_size("not a png").has_value());
}

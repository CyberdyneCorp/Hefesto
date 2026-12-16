# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# hefesto-bench-mcp-desktop: the desktop rows of openspec/changes/m11-agent-mcp-server
# design D20 (frame time while a client sends 100 read calls per second; approval card
# latency in frames), over the main window's MCP wiring and the real endpoint socket,
# rendering offscreen like bench/canvas. Desktop only (Vulkan renderer); headless.
#   build/<preset>/bench/mcp/desktop/hefesto-bench-mcp-desktop [--seconds S] [--output FILE]
# Owner: SHELL (m11-agent-mcp-server round 3, task 17.3); PERF wires it into perf.yml.

add_executable(hefesto-bench-mcp-desktop
  main.cpp)
target_link_libraries(hefesto-bench-mcp-desktop
  PRIVATE
    hefesto::shell_desktop
    hefesto::render_vk
    hefesto::platform_posix
    nlohmann_json::nlohmann_json)
hefesto_set_warnings(hefesto-bench-mcp-desktop)

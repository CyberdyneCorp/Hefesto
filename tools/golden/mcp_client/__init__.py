# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The scripted MCP client of the golden cases (m11-agent-mcp-server design D16, task 14.3).

Plain Python, standard library only; no MCP SDK. ``client.McpClient`` drives a server over stdio,
``driver`` runs a ``hefesto.mcp-transcript/1`` transcript through it, ``checks`` holds the setup,
equivalent-script and file checks, ``workspace`` builds the isolated project and home folders, and
``replay`` (``python3 -m mcp_client`` from tools/golden) replays every MCP case under
``tests/golden/AGENT/mcp/``.
"""

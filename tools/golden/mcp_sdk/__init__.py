# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""MCP-SDK-01..08: ``hefesto-cli mcp`` driven by the reference MCP Python SDK (CI only).

openspec/changes/m11-agent-mcp-server design D16, task 14.5, gate G1-SDK. The SDK is pinned in
``tools/golden/pins.toml`` (``[tools.mcp-python-sdk]``), fetched and verified by ``install.py`` and
installed only in the ``mcp-sdk`` job of ``.github/workflows/golden-capture.yml``; Hefesto never ships,
links or runs it (design D2).
"""

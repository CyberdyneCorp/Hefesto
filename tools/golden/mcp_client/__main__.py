# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""``python3 -m mcp_client`` (from tools/golden): replay the MCP golden cases (replay.py)."""
import sys

from .replay import main

sys.exit(main(sys.argv[1:]))

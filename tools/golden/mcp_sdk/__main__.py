# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""``python3 -m mcp_sdk`` (from tools/golden): see run.py."""
import sys

from .run import main

sys.exit(main(sys.argv[1:]))

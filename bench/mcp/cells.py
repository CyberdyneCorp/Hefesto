# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Large-cell generator of bench/mcp (m11-agent-mcp-server design D20, task 19.1).

``grid_mag(n)`` is a flat sky130A cell of n x n metal1 squares 0.5 µm wide and 0.1 µm apart (every
neighbour pair a metal1 spacing error): n = 300 is the cell whose DRC and extraction the cancel-latency
probe interrupts (as MCP-E2E-04), n = 1000 the 1,000,000-tile cell of the ``query_region`` workload.
The file is written without a timestamp so the same n always gives the same bytes.
"""
from __future__ import annotations

from pathlib import Path

PITCH = 120  # internal units of 5 nm (magscale 1 2): 0.6 µm
SIDE = 100   # 0.5 µm


def grid_lines(n: int, tech: str = "sky130A"):
    yield "magic"
    yield f"tech {tech}"
    yield "magscale 1 2"
    yield "timestamp 0"
    yield "<< metal1 >>"
    for row in range(n):
        y = row * PITCH
        for col in range(n):
            x = col * PITCH
            yield f"rect {x} {y} {x + SIDE} {y + SIDE}"
    yield "<< end >>"


def write_grid(path: Path, n: int, tech: str = "sky130A") -> Path:
    with path.open("w", encoding="ascii", newline="\n") as handle:
        for line in grid_lines(n, tech):
            handle.write(line + "\n")
    return path


def grid_bbox_um(n: int) -> list[float]:
    """The cell's bounding box in µm ([x1, y1, x2, y2])."""
    far = ((n - 1) * PITCH + SIDE) * 0.005
    return [0.0, 0.0, round(far, 3), round(far, 3)]


def rects_um(count: int, columns: int = 100) -> list[list[float]]:
    """``count`` disjoint 0.5 µm squares on a 1 µm pitch, ``columns`` per row (paint arguments)."""
    return [[float(i % columns), float(i // columns), i % columns + 0.5, i // columns + 0.5] for i in range(count)]

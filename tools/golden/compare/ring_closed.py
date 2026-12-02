# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Canonicalizer ``ring-closed``: the topology of a seal ring, layer by layer.

openspec/changes/m13-tapeout-sealring task 2.3 (design D14, TAPEOUT-SEAL-10; Q-TAPEOUT-33): a seal ring is
continuous only when, on every metal layer, its merged shapes form exactly one closed annulus. This
canonicalizer reduces a GDSII or OASIS stream to one verdict per layer, so the reference ring and Hefesto's
compare equal when they have the same topology and extent, and a capture shows at a glance whether the
reference ring is open (the gap Q-TAPEOUT-33 suspects) or taller than wide.

Rules:

* The stream is flattened as ``stream-geometry`` flattens it (every top cell, placements expanded, database
  units). Texts are ignored.
* Per ``layer/datatype``, the Manhattan polygons are cut into rectangles (non-zero winding) and merged.
  Polygons with other angles are not part of the topology; their number is reported (``non-manhattan N``),
  so a ring whose corners are 45-degree polygons is not called closed from its straight parts alone.
* The merged area is classified on its compressed grid: filled cells are connected through shared edges
  (two shapes touching only at a corner are not continuous metal), empty cells through edges and corners.
  A *hole* is an empty region that does not reach the outside.
  - one component with one hole: ``closed outer x1 y1 x2 y2 inner x1 y1 x2 y2`` (``inner`` is the hole's
    bounding box);
  - one component and no hole: ``open bbox ...`` (a gap: the ring is cut somewhere);
  - several components: ``components N gap G bbox ...`` (``G``, the smallest distance between two
    components, the larger of the x and y distances);
  - one component with several holes: ``self-intersecting holes N bbox ...``;
  - nothing: the layer is not listed.
* ``overlap A`` follows when the shapes of the layer overlap each other (the sum of their areas exceeds the
  merged area by ``A`` square database units): instances drawn on top of each other where a ring should
  abut. Overlaps inside one polygon list (self-overlapping polygons) count too.
* ``ring-closed:<L/D>[,<L/D>...]`` restricts the report to the listed layers (the metal layers of a PDK).
* A layer whose compressed grid would have more than ``MAX_GRID_CELLS`` cells (thousands of distinct edges,
  such as a slot array) gives ``too-large grid NX x NY cells`` instead of a verdict: the classification
  is linear in the grid's cells, which grow with the square of the edges.

A stream that cannot be decoded gives one ``error`` line, as in ``stream-geometry``.

Command line (from tools/golden): ``python3 -m compare.ring_closed FILE [L/D ...]`` prints the report.
"""
from __future__ import annotations

import sys
from collections import deque
from pathlib import Path

from goldenlib import oasis

from .polygon_set import canonical_rects
from .stream_geometry import (IDENTITY, _Flat, _flatten, _from_gds, _from_oasis, _is_manhattan, _top_cells,
                              manhattan_rects)

NAME = "ring-closed"
Rect = tuple[int, int, int, int]
Layer = tuple[int, int]


def _flat_polygons(data: bytes) -> dict[Layer, list[tuple]]:
    is_oasis = oasis.unwrap(data)[:len(oasis.MAGIC)] == oasis.MAGIC
    model = _from_oasis(data) if is_oasis else _from_gds(data)
    if model.cells and not _top_cells(model):
        raise ValueError("every cell is placed by another (recursive hierarchy)")
    flat = _Flat()
    for top in _top_cells(model):
        _flatten(model, top, IDENTITY, flat, ())
    return dict(flat.polygons)


class _Grid:
    """The merged rectangles of one layer on their compressed grid (one cell per pair of consecutive
    distinct x and y edges), padded with one empty row and column on every side."""

    def __init__(self, rects: list[Rect]) -> None:
        self.xs = sorted({x for r in rects for x in (r[0], r[2])})
        self.ys = sorted({y for r in rects for y in (r[1], r[3])})
        xi = {x: i + 1 for i, x in enumerate(self.xs)}
        yi = {y: j + 1 for j, y in enumerate(self.ys)}
        self.nx, self.ny = len(self.xs) + 1, len(self.ys) + 1  # cells 0..nx, 0..ny with the padding
        self.filled: set[tuple[int, int]] = set()
        if self.cells() > MAX_GRID_CELLS:
            return  # classify() reports the size; nothing is filled
        for x1, y1, x2, y2 in rects:
            self.filled.update((i, j) for i in range(xi[x1], xi[x2]) for j in range(yi[y1], yi[y2]))

    def inside(self, cell: tuple[int, int]) -> bool:
        return 0 <= cell[0] <= self.nx and 0 <= cell[1] <= self.ny

    def cells(self) -> int:
        """The number of cells of the padded grid."""
        return (self.nx + 1) * (self.ny + 1)

    def parts(self) -> list[set[tuple[int, int]]]:
        """The connected regions of filled cells, through shared edges (flooded from filled cells only)."""
        seen: set[tuple[int, int]] = set()
        return [self._flood(cell, True, EDGES, seen) for cell in sorted(self.filled) if cell not in seen]

    def holes(self) -> list[set[tuple[int, int]]]:
        """The empty regions (through edges and corners) that do not reach the outside: the outside is
        flooded once from the padding's corner, every empty cell left over belongs to a hole."""
        seen: set[tuple[int, int]] = set()
        self._flood((0, 0), False, EDGES_AND_CORNERS, seen)
        holes = []
        for i in range(1, self.nx):
            for j in range(1, self.ny):
                if (i, j) not in seen and (i, j) not in self.filled:
                    holes.append(self._flood((i, j), False, EDGES_AND_CORNERS, seen))
        return holes

    def _flood(self, start, want_filled: bool, steps, seen: set) -> set[tuple[int, int]]:
        region = {start}
        seen.add(start)
        queue = deque([start])
        while queue:
            i, j = queue.popleft()
            for di, dj in steps:
                nxt = (i + di, j + dj)
                if nxt in seen or not self.inside(nxt) or (nxt in self.filled) != want_filled:
                    continue
                seen.add(nxt)
                region.add(nxt)
                queue.append(nxt)
        return region

    def bbox(self, region: set[tuple[int, int]]) -> Rect:
        i1, i2 = min(i for i, _ in region), max(i for i, _ in region)
        j1, j2 = min(j for _, j in region), max(j for _, j in region)
        return self.xs[i1 - 1], self.ys[j1 - 1], self.xs[i2], self.ys[j2]


MAX_GRID_CELLS = 4_000_000
EDGES = ((1, 0), (-1, 0), (0, 1), (0, -1))
EDGES_AND_CORNERS = (*EDGES, (1, 1), (1, -1), (-1, 1), (-1, -1))


def _rect_text(r: Rect) -> str:
    return f"{r[0]} {r[1]} {r[2]} {r[3]}"


def _gap(a: list[Rect], b: list[Rect]) -> int:
    """The smallest distance between two rectangle sets (per pair, the larger of the x and y distances)."""
    return min(max(max(0, p[0] - q[2], q[0] - p[2]), max(0, p[1] - q[3], q[1] - p[3])) for p in a for q in b)


def _component_rects(grid: _Grid, region: set[tuple[int, int]]) -> list[Rect]:
    """A component's cells merged back into maximal rectangles (far fewer than its cells)."""
    return canonical_rects([(grid.xs[i - 1], grid.ys[j - 1], grid.xs[i], grid.ys[j]) for i, j in region])


def _min_gap(grid: _Grid, regions: list[set[tuple[int, int]]]) -> int:
    rects = [_component_rects(grid, region) for region in regions]
    return min(_gap(rects[a], rects[b]) for a in range(len(rects)) for b in range(a + 1, len(rects)))


def classify(rects: list[Rect]) -> str:
    """The verdict of one layer's merged rectangles (see the module rules); '' when there are none."""
    merged = canonical_rects(rects)
    if not merged:
        return ""
    grid = _Grid(merged)
    if grid.cells() > MAX_GRID_CELLS:
        return f"too-large grid {grid.nx + 1} x {grid.ny + 1} cells"
    parts = grid.parts()
    holes = grid.holes()
    whole = grid.bbox(set().union(*parts))
    if len(parts) > 1:
        return f"components {len(parts)} gap {_min_gap(grid, parts)} bbox {_rect_text(whole)}"
    if not holes:
        return f"open bbox {_rect_text(whole)}"
    if len(holes) > 1:
        return f"self-intersecting holes {len(holes)} bbox {_rect_text(whole)}"
    return f"closed outer {_rect_text(whole)} inner {_rect_text(grid.bbox(holes[0]))}"


def _area(rects) -> int:
    return sum((r[2] - r[0]) * (r[3] - r[1]) for r in rects)


def layer_report(polygons: list[tuple]) -> list[str]:
    """The report lines of one layer: its verdict, then ``overlap`` and ``non-manhattan`` when they apply."""
    pieces: list[list[Rect]] = []
    others = 0
    for polygon in polygons:
        if len(polygon) < 3:
            continue
        if _is_manhattan((*polygon, polygon[0])):
            pieces.append(manhattan_rects(polygon))
        else:
            others += 1
    rects = [r for piece in pieces for r in piece]
    verdict = classify(rects)
    lines = [verdict] if verdict else []
    overlap = sum(_area(canonical_rects(piece)) for piece in pieces) - _area(canonical_rects(rects))
    if overlap > 0:
        lines.append(f"overlap {overlap}")
    if others:
        lines.append(f"non-manhattan {others}")
    return lines


def parse_layers(spec: str) -> set[Layer]:
    """``"8/0,10/0"`` as a set of (layer, datatype)."""
    layers = set()
    for item in spec.split(","):
        layer, _, datatype = item.strip().partition("/")
        layers.add((int(layer), int(datatype or 0)))
    return layers


def report(data: bytes, layers: set[Layer] | None = None) -> str:
    """The canonical report of a stream: ``layer L/D <verdict>`` lines, in layer order."""
    try:
        polygons = _flat_polygons(data)
    except (ValueError, ZeroDivisionError) as error:  # GdsError and OasisError are ValueErrors
        return f"error {error}\n"
    lines = []
    for key in sorted(polygons):
        if layers is not None and key not in layers:
            continue
        lines += [f"layer {key[0]}/{key[1]} {line}" for line in layer_report(polygons[key])]
    return "\n".join(lines) + "\n" if lines else ""


def canonicalize(data: bytes) -> bytes:
    return report(data).encode("utf-8")


def parametrized(name: str):
    """``ring-closed:<L/D>[,<L/D>...]``: the report restricted to those layers; None when malformed."""
    try:
        layers = parse_layers(name.split(":", 1)[1])
    except ValueError:
        return None
    return lambda data: report(data, layers).encode("utf-8")


def main(argv: list[str]) -> int:
    if not argv:
        print("usage: python3 -m compare.ring_closed FILE [L/D ...]", file=sys.stderr)
        return 2
    layers = parse_layers(",".join(argv[1:])) if len(argv) > 1 else None
    sys.stdout.write(report(Path(argv[0]).read_bytes(), layers))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

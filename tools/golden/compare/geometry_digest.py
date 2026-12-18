# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Canonicalizer ``stream-geometry-digest``: a compact oracle of a large GDSII or OASIS stream.

Q-TAPEOUT-300 (openspec/changes/m13-tapeout-sealring round 3): the gf180mcu seal ring references of
TAPEOUT-SEAL-08 and -16 are 4 to 40 MB per file (120 MB for SEAL-08), too large to commit. The case
commits, instead of the stream, its digest: the ``stream-geometry`` canonical text (stream_geometry.py:
flat per-layer merged geometry, every rule of that comparator) summarised per layer. The capture
(capture.py) stores this digest in expected/ for every output whose comparator is in
``STORED_CANONICAL``; provenance.json keeps the SHA-256 of the raw reference stream, which a capture in CI
regenerates. The replay canonicalizes Hefesto's stream the same way, so both sides compare as digests.

Digest text (``stream-geometry-digest 1``)::

    stream-geometry-digest 1
    units <stream-geometry units line value>
    layer <L>/<D> rects <n> polygons <n> circles <n> area2 <twice the area> sha256 <hex>
    ...
    texts <n> sha256 <hex>
    <any error / missing cell line of the canonical text, verbatim>
    all sha256 <hex of the whole canonical text>

``area2`` is twice the summed area in database units squared (rectangles after merging, polygons by
the shoelace sum, so it stays an integer; circles count no area). A layer's ``sha256`` covers its
canonical lines, so two streams differ in a layer exactly when that layer's line differs, and the
digest names the layers that differ. Data that already is a digest (it starts with the header) is its
own canonical form: the committed expected file compares directly with a fresh stream.
"""
from __future__ import annotations

import hashlib

from . import stream_geometry

NAME = "stream-geometry-digest"
HEADER = b"stream-geometry-digest 1\n"


def _area2(line: str) -> int:
    kind, *values = line.split()
    numbers = [int(v) for v in values]
    if kind == "rect":
        x1, y1, x2, y2 = numbers
        return 2 * (x2 - x1) * (y2 - y1)
    if kind == "polygon":
        points = list(zip(numbers[0::2], numbers[1::2]))
        return abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(points, points[1:] + points[:1])))
    return 0


class _Layer:
    def __init__(self, key: str) -> None:
        self.key = key
        self.counts = {"rect": 0, "polygon": 0, "circle": 0}
        self.area2 = 0
        self.hash = hashlib.sha256()

    def add(self, line: str) -> None:
        kind = line.split(" ", 1)[0]
        self.counts[kind] = self.counts.get(kind, 0) + 1
        self.area2 += _area2(line)
        self.hash.update(line.encode("utf-8") + b"\n")

    def line(self) -> str:
        c = self.counts
        return (f"layer {self.key} rects {c['rect']} polygons {c['polygon']} circles {c['circle']} "
                f"area2 {self.area2} sha256 {self.hash.hexdigest()}")


def digest_text(geometry: str) -> str:
    """The digest of a ``stream-geometry`` canonical text."""
    out, layer, texts, other = [HEADER.decode().rstrip("\n")], None, [], []
    for line in geometry.splitlines():
        if line.startswith("layer "):
            if layer is not None:
                out.append(layer.line())
            layer = _Layer(line.split(" ", 1)[1])
        elif line.startswith(("rect ", "polygon ", "circle ")) and layer is not None:
            layer.add(line)
        elif line.startswith("text "):
            texts.append(line)
        elif line.startswith("units "):
            out.append(line)
        else:
            other.append(line)
    if layer is not None:
        out.append(layer.line())
    out.append(f"texts {len(texts)} sha256 {hashlib.sha256(''.join(t + chr(10) for t in texts).encode()).hexdigest()}")
    out += other
    out.append(f"all sha256 {hashlib.sha256(geometry.encode('utf-8')).hexdigest()}")
    return "\n".join(out) + "\n"


def canonicalize(data: bytes) -> bytes:
    if data.startswith(HEADER):
        return data
    return digest_text(stream_geometry.geometry_text(data)).encode("utf-8")

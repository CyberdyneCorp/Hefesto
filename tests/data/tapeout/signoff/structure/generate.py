#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Fixtures of the sign-off structural pass tests (m13-tapeout-signoff tasks 4.1-4.5).

Written with the clean-room record writers of tools/golden/authoring (``gdsgen``, ``oasgen``),
which share no code with Hefesto's GDS and OASIS codecs, so the scanner is checked against an
independent encoder. Run from anywhere; the files land next to this script and are committed:

- ``layout.gds``, ``layout.gds.gz``, ``layout.oas``: one layout in three containers (top
  ``chip`` with an SREF rotated 90 degrees and a 2 x 3 AREF of ``leaf``; ``leaf`` with a
  rectangle, a flush path and a text). The gzip member has mtime 0, so the bytes are stable.
- ``two_tops.gds``: tops ``alpha`` and ``beta`` ("Stop on missing top cell").
- ``no_structures.gds``: a library without structures (no top cell).
- ``counter.gds``: top ``counter`` ("Wrong top name for Tiny Tapeout").
- ``vendor_path.gds``: top ``chip`` placing vendor cell ``vendor_inv`` whose two-point path on
  68/20 has equal points ("Degenerate path in vendor GDS").
- ``sealring_marker.gds``: wafer.space-like top ``chip`` placing ``guard`` with a shape on
  167/5 ("Seal ring by marker layer").
- ``slash.gds``: top ``top`` placing ``top/inv`` ("Slash in subcell name").
- ``modal_list_reuse.oas``: one rectangle with a 1000-instance list repetition reused by 50
  three-byte rectangles through the modal repetition (Q-TAPEOUT-95, TAPEOUT-SIGNOFF-105; also
  the fuzz seeds ``hostile-modal-list-reuse-m00``/``-m04`` of ``fuzz_signoff_oasis_scan``).
"""
from __future__ import annotations

import gzip
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[4] / "tools" / "golden" / "authoring"))

import gdsgen as g  # noqa: E402
import oasgen as o  # noqa: E402


def layout_gds() -> bytes:
    leaf = g.structure("leaf", [
        g.rect(68, 20, 0, 0, 100, 50),
        g.path(67, 20, 20, [(0, 100), (200, 100)], pathtype=0),
        g.text(68, 5, (10, 10), "A"),
    ])
    chip = g.structure("chip", [
        g.rect(235, 4, 0, 0, 1000, 800),
        g.sref("leaf", (100, 100), angle=90.0),
        g.aref("leaf", 2, 3, (300, 300), (300 + 2 * 250, 300), (300, 300 + 3 * 120)),
    ])
    return g.library("lib", [leaf, chip])


def layout_oas() -> bytes:
    return o.oasis_file([
        o.cell("leaf"),
        o.rectangle(layer=68, datatype=20, width=100, height=50, x=0, y=0),
        o.path(layer=67, datatype=20, halfwidth=10, extensions=("flush", "flush"),
               points=o.polygon_points([(0, 100), (200, 100)]), x=0, y=100),
        o.text("A", layer=68, texttype=5, x=10, y=10),
        o.cell("chip"),
        o.rectangle(layer=235, datatype=4, width=1000, height=800, x=0, y=0),
        o.placement(cell="leaf", x=100, y=100, rotation=90),
        o.placement(cell="leaf", x=300, y=300, rep=o.matrix(2, 3, 250, 120)),
    ])


def modal_list_reuse_oas(instances: int = 1000, reuses: int = 50) -> bytes:
    """Top ``top``: one 5 x 5 RECTANGLE on 1/0 with a type-4 list repetition of ``instances``
    x offsets 10 apart, then ``reuses`` three-byte RECTANGLEs that reuse every modal field,
    the repetition included (type 0): the decoder hands over the whole list again each time."""
    rep = o.repetition(4, instances - 2, *([10] * (instances - 1)))
    records = [o.cell("top"), o.rectangle(layer=1, datatype=0, width=5, height=5, x=0, y=0, rep=rep)]
    records += [o.rectangle(rep=o.repetition(0))] * reuses
    return o.oasis_file(records)


def simple(top: str, children: dict[str, list[bytes]], top_elements: list[bytes]) -> bytes:
    structures = [g.structure(name, elements) for name, elements in children.items()]
    return g.library("lib", structures + [g.structure(top, top_elements)])


def main() -> None:
    files = {
        "layout.gds": layout_gds(),
        "layout.oas": layout_oas(),
        "two_tops.gds": g.library("lib", [
            g.structure("alpha", [g.rect(68, 20, 0, 0, 10, 10)]),
            g.structure("beta", [g.rect(68, 20, 0, 0, 10, 10)]),
        ]),
        "no_structures.gds": g.library("lib", []),
        "counter.gds": simple("counter", {}, [g.rect(68, 20, 0, 0, 10, 10)]),
        "vendor_path.gds": simple("chip", {"vendor_inv": [g.path(68, 20, 140, [(500, 500), (500, 500)])]},
                                  [g.sref("vendor_inv", (0, 0)), g.rect(235, 4, 0, 0, 2000, 2000)]),
        "sealring_marker.gds": simple("chip", {"guard": [g.rect(167, 5, 0, 0, 26000, 26000)]},
                                      [g.sref("guard", (0, 0)), g.rect(0, 0, 0, 0, 26000, 26000)]),
        "slash.gds": simple("top", {"top/inv": [g.rect(68, 20, 0, 0, 10, 10)]}, [g.sref("top/inv", (0, 0))]),
        "modal_list_reuse.oas": modal_list_reuse_oas(),
    }
    files["layout.gds.gz"] = gzip.compress(files["layout.gds"], mtime=0)
    for name, data in files.items():
        (HERE / name).write_bytes(data)


if __name__ == "__main__":
    main()

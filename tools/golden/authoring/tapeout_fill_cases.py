# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The TAPEOUT fill and density golden cases (TAPEOUT-FILL-01..11, TAPEOUT-FILL-DEN-01..10).

openspec/changes/m13-tapeout-fill design D16 (the case plan), D1 (gate G1) and task 4.2; the rows are in
tests/golden/TAPEOUT/CASES.md. Every input is generated here (GDS through gdsgen.py, ``.mag`` and Tcl as
text); expected/ is written only by capture.py in CI (golden-capture.yml), never here. Each case is one
of four kinds:

* **Tcl, both tools** (TAPEOUT-FILL-03, -05, -06, TAPEOUT-FILL-DEN-01): the casegen.py form. Magic and
  ``hefesto-cli --magic`` run the same ``input/commands.tcl`` on a PDK technology of the data sets of
  scripts/fetch_pdk.py (``cif ostyle wafflefill`` / ``metfill``, ``cif paint``, ``cif list coverage``).
* **open_pdks script** (TAPEOUT-FILL-01, -02, -04, -08, TAPEOUT-FILL-DEN-02..05): ``input/reference.sh``
  runs the pinned ``generate_fill.py``, ``generate_fill_mag.py`` or ``check_density.py`` (pins.toml
  ``[pdk_scripts.open_pdks]``, c6df28c1) in Magic's image, with ``PDK_ROOT`` the sky130 data set's
  ``libs.tech/magic`` staged under ``input/pdk``. The fill output is decompressed to ``fill_pattern.gds``
  for ``stream-hierarchy`` and ``stream-geometry``; the density report goes to ``<top>.check_density.log``
  (``density-text``), the name Hefesto's report has (Q-TAPEOUT-50).
* **KLayout deck** (TAPEOUT-FILL-DEN-06, -07, -10): ``input/klayout_density.py`` (a copy of
  tapeout_fill_klayout.py) runs the pinned deck in the image and writes what it states as a
  ``hefesto.density/1`` projection (``density-json:tol=0.001``). KLayout runs there only (P-18). The case
  manifest says ``tool = "magic"`` because goldenlib has no KLayout tool; the projection's ``reference``
  block records KLayout's version and the deck's pin.
* **wired for replay** (TAPEOUT-FILL-07, -09, -10, -11, TAPEOUT-FILL-DEN-08, -09): ``capture_blocked``
  names why there is nothing to capture from a reference tool: the deck or precheck runs on Hefesto's own
  fill output (07, 10, 11; run by the R3 KLayout replay job), or the oracle is by hand (09, DEN-08, DEN-09;
  ``input/oracle.json``).

The Hefesto side of the script and deck cases (``input/hefesto.tcl``) is provisional: it is fixed by the
COMMANDS workstream (task 9.1), which owns the ``fillgen`` and ``density`` syntax. ``fillgen`` and
``density`` are registered but answer CORE-NOTIMPL-011 (which a Tcl ``catch`` does not see with
magic-compat ON), so until a captured case replays, ``tests/golden/deviations.toml`` lists it as
deferred to M13 in a generated block (``--deviations``); the owning workstream adds the case to
``REPLAYED`` when it does.

    python3 tools/golden/authoring/tapeout_fill_cases.py              # write the case directories
    python3 tools/golden/authoring/tapeout_fill_cases.py --check      # rewrite in a scratch copy; diff
    python3 tools/golden/authoring/tapeout_fill_cases.py --dispatch   # the golden-capture.yml dispatch
    python3 tools/golden/authoring/tapeout_fill_cases.py --deviations # rewrite the deviations.toml block
    python3 tools/golden/authoring/tapeout_fill_cases.py --ci-capture cases.txt --image hefesto-golden:ci
"""
from __future__ import annotations

import argparse
import filecmp
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
import tomllib
from dataclasses import dataclass, field
from fractions import Fraction
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import casegen  # noqa: E402
import gdsgen  # noqa: E402
from casegen import GOLDEN, HEADER, REPO  # noqa: E402
from common import SKY130_TECH_EXTERNALS, pdk_tech_externals  # noqa: E402

AREA = "TAPEOUT"
CAPABILITY = "tapeout-fill-and-density"
DRIVER = "tapeout_fill_cases.py"
PREFIX = "TAPEOUT-FILL-"
SCRIPTS = "/opt/ref/share/pdk_scripts"
OPEN_PDKS = f"{SCRIPTS}/open_pdks/sky130/custom/scripts"
HARNESS = Path(__file__).resolve().parent / "tapeout_fill_klayout.py"
CASES_DIR = GOLDEN / AREA / "cases"

Rect = tuple[float, float, float, float]  # µm

# sky130 GDS layers (sky130A-GDS.tech and sky130A-cifin.tech of the data set): drawn, boundary, fill blockage.
SKY_DRAWN = {"FOM": (65, 20), "POLY": (66, 20), "LI1": (67, 20), "MET1": (68, 20), "MET2": (69, 20),
             "MET3": (70, 20), "MET4": (71, 20), "MET5": (72, 20)}
SKY_BOUND = (235, 4)
SKY_BLOCKS = ((22, 24), (33, 24), (67, 10), (62, 24), (105, 52), (107, 24), (112, 4), (117, 4))
SKY_MET2FILL = (41, 28)  # the precheck's met2 fill layer (met_min_ca_density.lydrc)
# IHP sg13g2 (density.drc): drawn and filler datatypes, boundaries.
IHP = {"Activ": (1, 0), "GatPoly": (5, 0), "Metal1": (8, 0), "Metal2": (10, 0), "prBoundary": (189, 0),
       "EdgeSeal": (39, 4)}
# gf180mcu (gf180mcu_fd_pv generic_layers.rb): the layers of the density deck, and PR_bndry.
GF_DENSITY = {"COMP": (22, 0), "Poly2": (30, 0), "Metal1": (34, 0), "Metal2": (36, 0), "Metal3": (42, 0),
              "Metal4": (46, 0), "Metal5": (81, 0), "MetalTop": (53, 0)}
GF_BOUNDARY = (0, 0)

PDK_MAGIC = {"source": "pdk", "path": "sky130A/libs.tech/magic", "to": "pdk/sky130A/libs.tech/magic"}
SKY_ENV = {"PDK_ROOT": "{work}/input/pdk", "PDK": "sky130A"}
HEFESTO_TCL_ARGS = ["--no-log", "{input}/hefesto.tcl"]


# --- geometry -------------------------------------------------------------------------------------

def um(value: float) -> int:
    """µm to GDS database units (1 nm)."""
    return round(value * 1000)


def _cut(rect: Rect, hole: Rect) -> list[Rect]:
    """``rect`` minus ``hole`` as up to four rectangles (below, above, left, right)."""
    x1, y1, x2, y2 = rect
    hx1, hy1, hx2, hy2 = max(x1, hole[0]), max(y1, hole[1]), min(x2, hole[2]), min(y2, hole[3])
    if hx1 >= hx2 or hy1 >= hy2:
        return [rect]
    parts = [(x1, y1, x2, hy1), (x1, hy2, x2, y2), (x1, hy1, hx1, hy2), (hx2, hy1, x2, hy2)]
    return [p for p in parts if p[0] < p[2] and p[1] < p[3]]


def subtract(rect: Rect, holes) -> list[Rect]:
    pieces = [rect]
    for hole in holes:
        pieces = [part for piece in pieces for part in _cut(piece, hole)]
    return pieces


def gds_rect(layer: tuple[int, int], rect: Rect) -> bytes:
    return gdsgen.rect(layer[0], layer[1], *(um(c) for c in rect))


def gds_file(top: str, elements: list[bytes], cells: tuple[bytes, ...] = ()) -> bytes:
    return gdsgen.library("lib", [*cells, gdsgen.structure(top, elements)])


def square(cx: float, cy: float, size: float) -> Rect:
    return (cx - size / 2, cy - size / 2, cx + size / 2, cy + size / 2)


# --- sky130 fill layouts --------------------------------------------------------------------------

def tile_holes(extent: Rect, step: float = 700.0, size: float = 8.0, offset: float = 300.0) -> list[Rect]:
    """One ``size`` µm hole per ``step`` tile of ``extent``, ``offset`` µm in (or at the middle of a clipped tile)."""
    x0, y0, x1, y1 = extent
    holes = []
    for ty in range(math.ceil((y1 - y0) / step)):
        for tx in range(math.ceil((x1 - x0) / step)):
            left, bottom = x0 + tx * step, y0 + ty * step
            width, height = min(step, x1 - left), min(step, y1 - bottom)
            holes.append(square(left + min(offset, width / 2), bottom + min(offset, height / 2), size))
    return holes


def blocked_chip(top: str, extent: Rect, holes: list[Rect], patches: tuple[Rect, ...] = (),
                 refs: tuple[tuple[str, tuple[float, float]], ...] = (), cells: tuple[bytes, ...] = ()) -> bytes:
    """A sky130 top whose extent is the boundary 235/4, covered by every fill-blockage layer except ``holes``
    (where fill lands), with ``patches`` of blockage inside them and ``refs`` placed at the given µm points."""
    elements = [gds_rect(SKY_BOUND, extent)]
    for layer in SKY_BLOCKS:
        elements += [gds_rect(layer, piece) for piece in subtract(extent, holes)]
        elements += [gds_rect(layer, patch) for patch in patches]
    elements += [gdsgen.sref(name, (um(x), um(y))) for name, (x, y) in refs]
    return gds_file(top, elements, cells)


def caravel_like(origin: tuple[float, float]) -> bytes:
    """The 2920 × 3520 µm test chip of TAPEOUT-FILL-01 at ``origin``: blocked except one 8 µm hole per
    700 µm tile (FOM and POLY fill only: the metal keepout is 3 µm) and a 24 µm hole across the corner of the
    first four tiles (every layer)."""
    x0, y0 = origin
    extent = (x0, y0, x0 + 2920.0, y0 + 3520.0)
    holes = [*tile_holes(extent), square(x0 + 700.0, y0 + 700.0, 24.0)]
    return blocked_chip("chip", extent, holes)


ANALOG_BOX = (200.0, 200.0, 230.0, 230.0)


def analog_cell() -> bytes:
    """``analog_blk``: 30 × 30 µm, its extent set by li1 and met1 squares in two corners."""
    return gdsgen.structure("analog_blk", [gds_rect(SKY_DRAWN["LI1"], (0.0, 0.0, 4.0, 4.0)),
                                           gds_rect(SKY_DRAWN["MET1"], (26.0, 26.0, 30.0, 30.0))])


def nofill_chip() -> bytes:
    """TAPEOUT-FILL-08: a 700 µm chip; hole A holds the analog instance, hole B a fill-blockage patch."""
    holes = [(197.0, 197.0, 233.0, 233.0), (458.0, 458.0, 482.0, 482.0)]
    return blocked_chip("chip", (0.0, 0.0, 700.0, 700.0), holes, patches=((466.0, 466.0, 474.0, 474.0),),
                        refs=(("analog_blk", ANALOG_BOX[:2]),), cells=(analog_cell(),))


# --- sky130 .mag input with a vendor abstract (TAPEOUT-FILL-04) -------------------------------------

MAG_UNITS = 200  # sky130A .mag with magscale 1 2: 5 nm per unit


def mag_units(value: float) -> int:
    return round(value * MAG_UNITS)


def mag_rects(rects) -> str:
    return "".join(f"rect {' '.join(str(mag_units(c)) for c in r)}\n" for r in rects)


def vendor_gds() -> tuple[bytes, int, int]:
    """The vendor GDS of ``vendor_ip`` (diffusion, implant, li1, met1) and its structure's byte range."""
    struct = gdsgen.structure("vendor_ip", [gds_rect(SKY_DRAWN["FOM"], (2.0, 2.0, 18.0, 18.0)),
                                            gds_rect((93, 44), (1.0, 1.0, 19.0, 19.0)),
                                            gds_rect(SKY_DRAWN["LI1"], (4.0, 4.0, 16.0, 6.0)),
                                            gds_rect(SKY_DRAWN["MET1"], (0.0, 0.0, 20.0, 20.0))])
    data = gdsgen.library("vendor", [struct])
    start = data.index(struct)
    return data, start, start + len(struct)


def vendor_mag(start: int, end: int) -> str:
    """The abstract view of ``vendor_ip``: met1 and li1 only, pointing to the vendor GDS."""
    body = ("<< locali >>\n" + mag_rects([(4.0, 4.0, 16.0, 6.0)]) + "<< metal1 >>\n"
            + mag_rects([(0.0, 0.0, 20.0, 20.0)]) + "<< properties >>\n"
            f"string GDS_FILE vendor_ip.gds\nstring GDS_START {start}\nstring GDS_END {end}\n"
            f"string FIXED_BBOX 0 0 {mag_units(20.0)} {mag_units(20.0)}\n")
    return f"magic\ntech sky130A\nmagscale 1 2\ntimestamp 100\n{body}<< end >>\n"


def chip_mag() -> str:
    """A 700 µm ``.mag`` top, obstructed (obsactive, fillblock) except a 40 µm hole around the vendor block."""
    free = subtract((0.0, 0.0, 700.0, 700.0), [(280.0, 280.0, 320.0, 320.0)])
    x, y = mag_units(290.0), mag_units(290.0)
    body = ("<< obsactive >>\n" + mag_rects(free) + "<< fillblock >>\n" + mag_rects(free)
            + f"use vendor_ip vendor_ip_0\ntimestamp 100\ntransform 1 0 {x} 0 1 {y}\n"
            f"box 0 0 {mag_units(20.0)} {mag_units(20.0)}\n"
            f"<< properties >>\nstring FIXED_BBOX 0 0 {mag_units(700.0)} {mag_units(700.0)}\n")
    return f"magic\ntech sky130A\nmagscale 1 2\ntimestamp 100\n{body}<< end >>\n"


# --- sky130 density layouts (check_density.py) -------------------------------------------------------

DEN_STEP = 70.0
UNIFORM = {"FOM": 0.45, "POLY": 0.20, "LI1": 0.50, "MET1": 0.50, "MET2": 0.30, "MET3": 0.70, "MET4": 0.50,
           "MET5": 0.60}


# The li1 and metal layers alternate between the tile's left and right edges, so that the flattened content
# of every tile spans the whole tile (check_density.py measures each tile over its content's bounding box).
# FOM and POLY stay INSET µm inside the tile: on read, sky130's cifinput grows a pwell 0.13 µm around
# diffusion (and poly over diffusion makes devices), which would reach into the neighbouring tiles and past
# the layout's extent (golden-capture run 46921876421).
RIGHT_EDGE = frozenset({"POLY", "MET1", "MET3", "MET5"})
INSET = frozenset({"FOM", "POLY"})
MARGIN = 2.0


def strips(tile: Rect, fraction: float, layer: str) -> list[Rect]:
    """``fraction`` of ``tile`` as one strip at its left or right edge (RIGHT_EDGE): full height, or inset by
    MARGIN on every side for INSET layers (width on the 10 nm grid)."""
    x1, y1, x2, y2 = tile
    margin = MARGIN if layer in INSET else 0.0
    width = round((x2 - x1) * (y2 - y1) * fraction / (y2 - y1 - 2 * margin), 2)
    if width <= 0:
        return []
    left, right, bottom, top = x1 + margin, x2 - margin, y1 + margin, y2 - margin
    return [(right - width, bottom, right, top)] if layer in RIGHT_EDGE else [(left, bottom, left + width, top)]


def tiles(width: float, height: float):
    """The 70 µm tiles of a ``width`` × ``height`` µm layout at the origin, row-major, clipped."""
    for ty in range(math.ceil(height / DEN_STEP)):
        for tx in range(math.ceil(width / DEN_STEP)):
            x, y = tx * DEN_STEP, ty * DEN_STEP
            yield tx, ty, (x, y, min(x + DEN_STEP, width), min(y + DEN_STEP, height))


def density_chip(width: float, height: float, fractions, sparse=None) -> bytes:
    """A layout whose tile (tx, ty) has ``fractions(tx, ty)[layer]`` of each layer; ``sparse(tx, ty)``
    replaces a tile's content when it returns a list of (layer, rect)."""
    elements = []
    for tx, ty, tile in tiles(width, height):
        special = sparse(tx, ty, tile) if sparse else None
        if special is not None:
            elements += [gds_rect(SKY_DRAWN[layer], rect) for layer, rect in special]
            continue
        for layer, fraction in fractions(tx, ty).items():
            elements += [gds_rect(SKY_DRAWN[layer], rect) for rect in strips(tile, fraction, layer)]
    return gds_file("chip", elements)


def uniform(_tx: int, _ty: int) -> dict[str, float]:
    return dict(UNIFORM)


def by_column(tx: int, _ty: int) -> dict[str, float]:
    """TAPEOUT-FILL-DEN-03: MET1 and MET2 rise by column, so the two windows differ."""
    return {**UNIFORM, "MET1": round(0.30 + 0.04 * tx, 2), "MET2": round(0.60 - 0.03 * tx, 2)}


SPARSE_TILE = (3, 3)
SPARSE_SQUARE = 10.0


def corner_square(tx: int, ty: int, tile: Rect):
    """TAPEOUT-FILL-DEN-05: tile (3, 3) holds only a 10 µm MET1 square in its lower-left corner."""
    if (tx, ty) != SPARSE_TILE:
        return None
    return [("MET1", (tile[0], tile[1], tile[0] + SPARSE_SQUARE, tile[1] + SPARSE_SQUARE))]


def sparse_oracle() -> dict:
    """The hand oracle of TAPEOUT-FILL-DEN-05 (Q-TAPEOUT-5): the one MET1 window of the 700 µm layout,
    as check_density.py computes it (each tile's coverage over its content's bounding box) and as the
    true window density (covered area over window area), exactly."""
    tile_area = Fraction(int(DEN_STEP) ** 2)
    full = Fraction(1, 2)
    reference = (99 * full + 1) / 100
    true = (99 * full * tile_area + Fraction(int(SPARSE_SQUARE) ** 2)) / (100 * tile_area)
    return {"layer": "MET1", "window": [0, 0], "reference_value": float(reference), "true_value": float(true),
            "reference_text": f"{float(reference):.3f}", "flagged": abs(reference - true) >= Fraction(1, 1000),
            "source": "hand oracle (exact arithmetic; tile (3, 3) holds only a 10 um MET1 square)"}


# --- KLayout deck layouts ---------------------------------------------------------------------------

def precheck_chip() -> bytes:
    """TAPEOUT-FILL-DEN-06: a 1000 µm sky130 chip whose met2 and met2fill overlap (merged 0.55, unmerged
    0.65), with li1 0.30, met1 0.70, met3 and met4 0.50 and met5 0.80 of the boundary."""
    side = 1000.0
    elements = [gds_rect(SKY_BOUND, (0.0, 0.0, side, side)),
                gds_rect(SKY_DRAWN["MET2"], (0.0, 0.0, 450.0, side)),
                gds_rect(SKY_MET2FILL, (350.0, 0.0, 550.0, side))]
    for layer, fraction in (("LI1", 0.30), ("MET1", 0.70), ("MET3", 0.50), ("MET4", 0.50), ("MET5", 0.80)):
        elements.append(gds_rect(SKY_DRAWN[layer], (0.0, 0.0, side * fraction, side)))
    return gds_file("chip", elements)


PRECHECK_ORACLE = {"m2.pd.1d": {"merged": 0.55, "unmerged": 0.65},
                   "source": "hand oracle: met2 0..450 um and met2fill 350..550 um over a 1000 um boundary"}


def ihp_chip(top: str, width: float, height: float) -> bytes:
    """An IHP chip with prBoundary, Activ in 100 µm columns of rising density (5 %..19 %, every 800 µm
    window under AFil.g2's 25 %) and Metal1 at 80 % (every window over the 75 % maximum)."""
    elements = [gds_rect(IHP["prBoundary"], (0.0, 0.0, width, height)),
                gds_rect(IHP["Metal1"], (0.0, 0.0, width * 0.8, height))]
    for column in range(math.ceil(width / 100.0)):
        x = column * 100.0
        fraction = 0.05 + 0.01 * (column % 15)
        elements.append(gds_rect(IHP["Activ"], (x, 0.0, x + min(100.0, width - x) * fraction, height)))
    return gds_file(top, elements)


def ihp_native_input() -> bytes:
    """TAPEOUT-FILL-07: 1000 µm IHP chip with 5 % Metal2 drawn (spec "IHP metal fill meets window minimum")."""
    return gds_file("chip", [gds_rect(IHP["prBoundary"], (0.0, 0.0, 1000.0, 1000.0)),
                             gds_rect(IHP["Metal2"], (0.0, 0.0, 50.0, 1000.0))])


def gf_native_input() -> bytes:
    """TAPEOUT-FILL-10: 2 mm gf180mcu chip with 10 % Metal2 and a COMP block."""
    return gds_file("chip", [gds_rect(GF_BOUNDARY, (0.0, 0.0, 2000.0, 2000.0)),
                             gds_rect(GF_DENSITY["Metal2"], (0.0, 0.0, 200.0, 2000.0)),
                             gds_rect(GF_DENSITY["COMP"], (800.0, 800.0, 1200.0, 1200.0))])


GF_STEPS = 101  # densities 0.00 .. 1.00
GF_SIDE = 1000.0


def gf_density_tops() -> bytes:
    """TAPEOUT-FILL-DEN-10: one top ``den_NNN`` per density NNN/100, every density layer of the deck at
    that fraction of a 1000 µm chip (PR_bndry 0/0 fixes the extent)."""
    structures = []
    for step in range(GF_STEPS):
        width = GF_SIDE * step / 100
        elements = [gds_rect(GF_BOUNDARY, (0.0, 0.0, GF_SIDE, GF_SIDE))]
        if width > 0:
            elements += [gds_rect(layer, (0.0, 0.0, width, GF_SIDE)) for layer in GF_DENSITY.values()]
        structures.append(gdsgen.structure(f"den_{step:03d}", elements))
    return gdsgen.library("lib", structures)


def boundary_chips() -> dict[str, bytes]:
    """TAPEOUT-FILL-DEN-08: a sky130 top with neither 235/4 nor FIXED_BBOX, and an IHP top whose prBoundary
    and EdgeSeal boundary differ in area."""
    sky = gds_file("nobound", [gds_rect(SKY_DRAWN["MET1"], (10.0, 20.0, 710.0, 720.0))])
    ihp = gds_file("twobound", [gds_rect(IHP["prBoundary"], (0.0, 0.0, 1000.0, 1000.0)),
                                gds_rect(IHP["EdgeSeal"], (0.0, 0.0, 1000.0, 980.0)),
                                gds_rect(IHP["Metal1"], (0.0, 0.0, 500.0, 1000.0))])
    return {"nobound.gds": sky, "twobound.gds": ihp}


# --- case model ------------------------------------------------------------------------------------

@dataclass
class Case:
    """One non-casegen case: the manifest and its generated input files."""
    id: str
    requirements: list[str]
    description: str
    reference: dict
    outputs: list[tuple[str, str, str, list[str]]]          # (name, source, comparator, masks)
    files: dict[str, str | bytes] = field(default_factory=dict)
    externals: list[dict] = field(default_factory=list)
    env: dict = field(default_factory=dict)
    hefesto: dict = field(default_factory=dict)
    notes: list[str] = field(default_factory=list)
    capture_blocked: str = ""

    @property
    def root(self) -> Path:
        return CASES_DIR / self.id


def _toml(value) -> str:
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, int):
        return str(value)
    if isinstance(value, list):
        return "[" + ", ".join(_toml(v) for v in value) + "]"
    return json.dumps(value)


def _table(name: str, table: dict) -> str:
    return f"\n[{name}]\n" + "".join(f"{key} = {_toml(value)}\n" for key, value in table.items())


def case_toml(case: Case) -> str:
    head = [HEADER.rstrip("\n"), "#", f"# {case.id} ({AREA}/CASES.md). Inputs only: expected/ is written by",
            f"# capture.py in CI (golden-capture.yml). Generated by tools/golden/authoring/{DRIVER}.",
            *(f"# {note}" for note in case.notes), "", "schema = 1", f"id = {_toml(case.id)}",
            f"area = {_toml(AREA)}", f"capability = {_toml(CAPABILITY)}",
            f"requirements = {_toml(case.requirements)}", 'tool = "magic"', f"description = {_toml(case.description)}"]
    if case.capture_blocked:
        head.append(f"capture_blocked = {_toml(case.capture_blocked)}")
    text = "\n".join(head) + "\n" + _table("reference", case.reference)
    if case.env:
        text += _table("env", case.env)
    text += _table("hefesto", case.hefesto or {"args": HEFESTO_TCL_ARGS, "requires_commands": ["fillgen"]})
    for ext in case.externals:
        text += "\n[[external]]\n" + "".join(f"{k} = {_toml(v)}\n" for k, v in ext.items())
    for name, source, comparator, masks in case.outputs:
        text += (f"\n[[outputs]]\nname = {_toml(name)}\nsource = {_toml(source)}\ncomparator = {_toml(comparator)}\n"
                 f"masks = {_toml(masks)}\n")
    return text


def write_case(case: Case, cases_dir: Path = CASES_DIR) -> Path:
    root = cases_dir / case.id
    inp = root / "input"
    inp.mkdir(parents=True, exist_ok=True)
    (root / "case.toml").write_text(case_toml(case), encoding="utf-8")
    for name, content in case.files.items():
        target = inp / name
        target.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(content, bytes):
            target.write_bytes(content)
        else:
            target.write_text(content, encoding="utf-8", newline="")
    return root


# --- reference and Hefesto scripts --------------------------------------------------------------------

def fill_reference(case_id: str, script: str, layout: str) -> str:
    """``input/reference.sh`` of an open_pdks fill case: the script on ``layout`` in input/ (it writes next to
    its input), then ``<stem>_fill_pattern.gds.gz`` decompressed to the work directory's fill_pattern.gds."""
    stem = layout.split(".", 1)[0]
    return (f"#!/bin/sh\n# {case_id} reference: open_pdks {script} @ c6df28c1 (pins.toml [pdk_scripts.open_pdks])\n"
            f"# on input/{layout}, with PDK_ROOT and PDK from case.toml [env].\nset -u\ncd input\n"
            f"python3 {OPEN_PDKS}/{script} {layout}\nstatus=$?\n"
            "python3 -c 'import gzip, shutil, sys; shutil.copyfileobj(gzip.open(sys.argv[1]), "
            "open(sys.argv[2], \"wb\"))' \\\n"
            f"    {stem}_fill_pattern.gds.gz ../fill_pattern.gds || status=1\nexit $status\n")


def density_reference(case_id: str) -> str:
    """``input/reference.sh`` of a check_density.py case: its whole stdout is the report text."""
    return (f"#!/bin/sh\n# {case_id} reference: open_pdks check_density.py @ c6df28c1 "
            "(pins.toml [pdk_scripts.open_pdks])\n# on input/chip.gds; its stdout is the report text of "
            "Q-TAPEOUT-50 (<top>.check_density.log).\nset -u\ncd input\n"
            f"python3 {OPEN_PDKS}/check_density.py chip.gds > ../chip.check_density.log\nexit $?\n")


def gate(command: str, probe: str) -> list[str]:
    """Until ``command`` works, raise the unknown-command code replay.py turns into a skip (hefesto-cli reports an
    unknown Tcl command as SCRIPT-TCL-001, and the scaffold's commands answer CORE-NOTIMPL-011)."""
    return [f"if {{[catch {{{probe}}} probe] && [regexp {{invalid command name|NOTIMPL}} $probe]}} {{",
            f'    error "CMD-DISPATCH-001: {command} is not implemented yet ($probe)"', "}"]


def hefesto_fill_tcl(case_id: str, layout: str, extra: tuple[str, ...] = ()) -> str:
    """The Hefesto side of a generate_fill.py case (m13-tapeout-fill round 3): the sky130A technology the
    project pins (the fill reads ``sky130A-GDS.tech`` beside it, as the reference does), ``fillgen run
    input/<layout>`` (Q-TAPEOUT-310; the output goes beside the input, as the reference's does), then the
    output decompressed through a gunzip channel (a binary ``puts`` of the whole stream does not survive
    hefesto-cli's ``puts`` wrapper). Paths stay relative to the work directory: hefesto-cli resolves file
    commands there, not in a Tcl ``cd`` directory."""
    stem = layout.split(".", 1)[0]
    return "\n".join([
        f"# {case_id}, Hefesto side (m13-tapeout-fill round 3 syntax).",
        "# sky130 tiled fill of the input, then its output decompressed as input/reference.sh does.",
        *gate("fillgen", "fillgen status"), SKY_TECH_LOAD, *extra,
        f"fillgen run input/{layout}",
        f"set in [open input/{stem}_fill_pattern.gds.gz rb]", "zlib push gunzip $in",
        "set out [open fill_pattern.gds wb]", "fcopy $in $out", "close $in", "close $out",
        "quit -noprompt"]) + "\n"


# The sky130A technology the reference's magicrc loads, staged by PDK_MAGIC.
SKY_TECH_LOAD = "tech load input/pdk/sky130A/libs.tech/magic/sky130A.tech -noprompt"


def hefesto_density_tcl(case_id: str, layout: str, output: str, setup: tuple[str, ...] = (),
                        options: str = "") -> str:
    """``density check input/<layout>... [options] -o .`` (task 9.1 syntax, Q-TAPEOUT-137) after ``setup``.

    hefesto-cli runs in the work directory and its commands resolve paths there (a Tcl ``cd`` does not move
    them), so the inputs are named under input/ and the reports go to the work directory."""
    layouts = " ".join(f"input/{name}" for name in layout.split())
    return "\n".join([
        f"# {case_id}, Hefesto side (m13-tapeout-fill task 9.1 syntax).",
        f"# density check of the input; the report files go to the work directory ({output}).",
        *gate("density", "density rules"), *setup,
        f"density check {layouts}{' ' + options if options else ''} -o .", "quit -noprompt"]) + "\n"


def deck_toml(deck: str, layouts: list[dict], mode: str = "projection", extent: Rect | None = None) -> str:
    lines = ["# The KLayout deck run of this case (input/klayout_density.py, a copy of",
             "# tools/golden/authoring/tapeout_fill_klayout.py).", "schema = 1", f"deck = {_toml(deck)}",
             f"mode = {_toml(mode)}"]
    if extent is not None:
        lines.append("extent_um = [" + ", ".join(f"{c:.1f}" for c in extent) + "]")
    for layout in layouts:
        lines += ["", "[[layouts]]", *(f"{k} = {_toml(v) if not isinstance(v, float) else f'{v:.2f}'}"
                                       for k, v in layout.items())]
    return "\n".join(lines) + "\n"


KLAYOUT_REFERENCE = {"argv": ["python3", "input/klayout_density.py", "input/deck.toml"], "timeout_s": 3600}
# One output per case: stream-hierarchy compares each tile's own geometry per layer as well as the
# structures, so it covers stream-geometry for the tiled outputs (TAPEOUT-FILL-01, -02); the single-tile
# cases (-04, -08) use stream-geometry, design D16.
# Hefesto's tile streams carry the time of the run as their BGNLIB and BGNSTR modification dates, so the
# cross-platform determinism job saw the legs differ in those bytes only (CI run 50432441418): masked as FILL-03's.
HIERARCHY_OUTPUT = [("fill_pattern.gds", "fill_pattern.gds", "stream-hierarchy", ["gds-mod-dates"])]
GEOMETRY_OUTPUT = [("fill_pattern.gds", "fill_pattern.gds", "stream-geometry", ["gds-mod-dates"])]
REQ_TILED = "sky130 tiled fill generation"
REQ_WAFFLE = "sky130 wafflefill style semantics"
REQ_STEPPED = "sky130 stepped density check"
REQ_RULES = "Density rule sets"


def harness_files() -> dict[str, str]:
    return {"klayout_density.py": HARNESS.read_text(encoding="utf-8")}


# --- the cases -------------------------------------------------------------------------------------------

def fill_script_case(case_id: str, requirements: list[str], description: str, files: dict,
                     script: str = "generate_fill.py", layout: str = "chip.gds", extra_tcl=(), notes=(),
                     outputs=None) -> Case:
    return Case(case_id, requirements, description,
                reference={"argv": ["sh", "input/reference.sh"], "timeout_s": 3600},
                outputs=list(outputs or GEOMETRY_OUTPUT), externals=[dict(PDK_MAGIC)], env=dict(SKY_ENV),
                files={**files, "reference.sh": fill_reference(case_id, script, layout),
                       "hefesto.tcl": hefesto_fill_tcl(case_id, layout, tuple(extra_tcl))},
                notes=list(notes))


def fill_script_cases() -> list[Case]:
    return [
        fill_script_case("TAPEOUT-FILL-01", [REQ_TILED, REQ_WAFFLE],
                         "generate_fill.py on a 2920 x 3520 um Caravel-like chip (boundary 235/4, fill-blocked "
                         "except one hole per tile): 30 tiles, names, COMMENT boxes, fill per layer.",
                         {"chip.gds": caravel_like((0.0, 0.0))}, outputs=HIERARCHY_OUTPUT),
        fill_script_case("TAPEOUT-FILL-02", [REQ_TILED],
                         "TAPEOUT-FILL-01 with the origin at (100, 100) um: the clamp of Q-TAPEOUT-4 leaves the last "
                         "column 20 um wide.", {"chip.gds": caravel_like((100.0, 100.0))},
                         outputs=HIERARCHY_OUTPUT),
        fill_script_case("TAPEOUT-FILL-04", [REQ_TILED],
                         "generate_fill_mag.py on a .mag top with a vendor abstract (met1 and li1 only; the vendor "
                         "GDS has diffusion and nsdm): fill lands over the vendor block.",
                         {"chip.mag": chip_mag(), "vendor_ip.mag": vendor_mag(*vendor_gds()[1:]),
                          "vendor_ip.gds": vendor_gds()[0]}, script="generate_fill_mag.py", layout="chip.mag"),
        fill_script_case("TAPEOUT-FILL-08", [REQ_TILED, "Fill blockage and protected regions"],
                         "generate_fill.py on a 700 um chip: a fill-blockage patch in one hole, the instance "
                         "analog_blk_0 (200..230 um) in the other; Hefesto marks the instance no-fill (oracle).",
                         {"chip.gds": nofill_chip(),
                          "oracle.json": json.dumps({"nofill_cell": "analog_blk", "instance_box_um": ANALOG_BOX,
                                                     "check": "no Hefesto fill shape intersects instance_box_um",
                                                     "source": "hand oracle (spec: Analog block protected)"},
                                                    indent=2) + "\n"},
                         extra_tcl=("gds read input/chip.gds", "load chip", "fillgen nofill add analog_blk_0"),
                         notes=["The reference has no no-fill instance: its fill covers the analog block, which",
                                "the oracle checks Hefesto's does not (design D16: stream_geometry for the",
                                "fillblock part)."]),
    ]


def density_script_case(case_id: str, description: str, layout: bytes, requirements=None, files=None,
                        error: bool = False) -> Case:
    outputs = [("chip.check_density.log", "chip.check_density.log", "density-text", [])]
    reference = {"argv": ["sh", "input/reference.sh"], "timeout_s": 1800}
    if error:
        reference["allow_nonzero_exit"] = True
        outputs.append(("exitcode.txt", "exitcode", "bytes", []))
    return Case(case_id, requirements or [REQ_STEPPED, "Density report"], description, reference=reference,
                outputs=outputs, externals=[dict(PDK_MAGIC)], env=dict(SKY_ENV),
                files={"chip.gds": layout, "reference.sh": density_reference(case_id),
                       "hefesto.tcl": hefesto_density_tcl(case_id, "chip.gds", "chip.check_density.log",
                                                          (SKY_TECH_LOAD,)),
                       **(files or {})},
                hefesto={"args": HEFESTO_TCL_ARGS, "requires_commands": ["density"]})


def density_script_cases() -> list[Case]:
    return [
        density_script_case("TAPEOUT-FILL-DEN-02", "check_density.py on a 700 x 700 um layout of uniform density "
                            "per 70 um tile (MET2 under, MET3 over its limit).", density_chip(700.0, 700.0, uniform)),
        density_script_case("TAPEOUT-FILL-DEN-03", "check_density.py on a 735 x 700 um layout: xtiles 11, xfrac "
                            "0.500, window (1, 0) with A = 95, global A_g = 105.",
                            density_chip(735.0, 700.0, by_column)),
        density_script_case("TAPEOUT-FILL-DEN-04", "check_density.py on a 500 x 900 um layout: the too-small error.",
                            density_chip(500.0, 900.0, uniform), error=True),
        density_script_case("TAPEOUT-FILL-DEN-05", "check_density.py on a 700 um layout whose tile (3, 3) holds only "
                            "a 10 um MET1 square: per-tile (bbox) value vs the true window value (oracle).",
                            density_chip(700.0, 700.0, uniform, sparse=corner_square),
                            files={"oracle.json": json.dumps(sparse_oracle(), indent=2) + "\n"}),
    ]


# The Hefesto side of a deck case: the technology to load and the rule set (Q-TAPEOUT-137). The sky130
# precheck case loads the sky130A technology staged by PDK_MAGIC; the others have no PDK input yet.
IHP_MAGIC = {"source": "pdk", "set": "ihp", "path": "ihp-sg13g2/libs.tech/magic", "to": "pdk/ihp-sg13g2/libs.tech/magic"}
IHP_TECH_LOAD = "tech load input/pdk/ihp-sg13g2/libs.tech/magic/ihp-sg13g2.tech -noprompt"
GF_MAGIC = {"source": "pdk", "set": "gf180mcu", "path": "gf180mcuD/libs.tech/magic", "to": "pdk/gf180mcuD/libs.tech/magic"}
GF_TECH_LOAD = "tech load input/pdk/gf180mcuD/libs.tech/magic/gf180mcuD.tech -noprompt"
DECK_SETUP = {"mpw-precheck": ((SKY_TECH_LOAD,), "-rules sky130-precheck", [PDK_MAGIC]),
              "ihp": ((IHP_TECH_LOAD,), "", [IHP_MAGIC])}


def klayout_case(case_id: str, requirements: list[str], description: str, deck: str, layouts: dict[str, bytes],
                 outputs: list[str], files=None, mode: str = "projection", extent=None, blocked: str = "") -> Case:
    entries = [{"gds": f"input/{name}", "top": name.split(".", 1)[0]} for name in layouts]
    comparator = "density-json:tol=0.001"
    setup, options, externals = DECK_SETUP.get(deck, ((), "", []))
    return Case(case_id, requirements, description, reference=dict(KLAYOUT_REFERENCE),
                outputs=[(name, name, comparator, []) for name in outputs],
                files={**layouts, **harness_files(), "deck.toml": deck_toml(deck, entries, mode, extent),
                       **(files or {}),
                       "hefesto.tcl": hefesto_density_tcl(case_id, " ".join(layouts), ", ".join(outputs), setup,
                                                          options)},
                externals=[dict(e) for e in externals],
                hefesto={"args": HEFESTO_TCL_ARGS, "requires_commands": ["density"]}, capture_blocked=blocked)


def native_fill_case(case_id: str, requirements: list[str], description: str, deck: str, layout: bytes,
                     tech_load: str, magic: dict) -> Case:
    """The PDK's native fill of input/chip.gds: Hefesto writes the filled layout (chip_filled.gds, the deck's
    input in the KLayout replay job) and its density report of it (chip.json)."""
    case = klayout_case(case_id, requirements, description, deck, {"chip.gds": layout}, ["chip.json"],
                        blocked=REPLAY_JOB)
    case.externals = [dict(magic)]
    case.hefesto = {**case.hefesto, "requires_commands": ["density", "fillgen"]}
    case.files["hefesto.tcl"] = "\n".join([
        f"# {case_id}, Hefesto side (m13-tapeout-fill tasks 8.1, 8.2).",
        "# The default (native) fill, the filled layout chip_filled.gds and its density report (chip.json).",
        *gate("fillgen", "fillgen recipe list"), tech_load,
        "fillgen run input/chip.gds", "load chip", "gds write chip_filled", "density check -o .",
        "quit -noprompt"]) + "\n"
    return case


def gf_rules_case() -> Case:
    layouts = [{"gds": "input/steps.gds", "top": f"den_{step:03d}", "density": step / 100} for step in range(GF_STEPS)]
    case = klayout_case("TAPEOUT-FILL-DEN-10", [REQ_RULES], "The gf180mcu density deck of the pinned "
                        "gf180mcu_fd_pv on 101 layouts stepping every density layer from 0 to 100 %: the rule "
                        "list (id, scope, bound) as rules.json (Q-TAPEOUT-7).", "gf180mcu", {}, ["rules.json"])
    case.files = {"steps.gds": gf_density_tops(), **harness_files(),
                  "deck.toml": deck_toml("gf180mcu", layouts, "rules", (0.0, 0.0, GF_SIDE, GF_SIDE)),
                  "hefesto.tcl": "\n".join([
                      "# TAPEOUT-FILL-DEN-10, Hefesto side (m13-tapeout-fill task 9.1 syntax).",
                      "# The built-in gf180mcu rule set as a hefesto.density/1 rule list.",
                      *gate("density", "density rules"),
                      "density rules gf180mcuD -json rules.json",
                      "quit -noprompt"]) + "\n"}
    case.notes = ["Task 4.5 (RECIPE) folds rules.json into assets/tapeout/fill/gf180mcu.json."]
    return case


REPLAY_JOB = ("the KLayout replay job of round 3 (design D1, task 4.4) runs the deck on Hefesto's fill output; "
              "there is no reference tool run to capture")


def klayout_cases() -> list[Case]:
    return [
        klayout_case("TAPEOUT-FILL-DEN-06", [REQ_RULES], "mpw_precheck met_min_ca_density.lydrc on a 1000 um sky130 "
                     "chip whose met2 and met2fill overlap: the deck's values and verdicts (KLayout measures the "
                     "merged area); the unmerged sum by oracle (Q-TAPEOUT-10).", "mpw-precheck",
                     {"chip.gds": precheck_chip()}, ["chip.json"],
                     files={"oracle.json": json.dumps(PRECHECK_ORACLE, indent=2) + "\n"}),
        klayout_case("TAPEOUT-FILL-DEN-07", [REQ_RULES, "Density boundary selection"], "IHP density.drc on a 1000 x "
                     "1000 um and a 1700 x 900 um chip: failing 800/400 um windows with the backup edge row and "
                     "column, and the global rules.", "ihp",
                     {"chip1000.gds": ihp_chip("chip1000", 1000.0, 1000.0),
                      "chip1700.gds": ihp_chip("chip1700", 1700.0, 900.0)}, ["chip1000.json", "chip1700.json"]),
        gf_rules_case(),
        native_fill_case("TAPEOUT-FILL-07", ["Native fill for KLayout-only PDKs", REQ_RULES], "IHP native fill of a "
                     "1000 um chip with 5 % Metal2, then the IHP density deck on the filled layout: its verdicts "
                     "and failing windows against Hefesto's report.", "ihp", ihp_native_input(), IHP_TECH_LOAD, IHP_MAGIC),
        native_fill_case("TAPEOUT-FILL-10", ["Fill recipe registry", "Native fill for KLayout-only PDKs"],
                     "gf180mcu-native fill of a 2 mm chip with 10 % Metal2 and a COMP block, then the gf180mcu "
                     "density deck on the filled layout (Q-TAPEOUT-7).", "gf180mcu", gf_native_input(), GF_TECH_LOAD, GF_MAGIC),
    ]


def oracle_case(case_id: str, requirements: list[str], description: str, files: dict, outputs: list[str],
                blocked: str, requires: str = "fillgen") -> Case:
    return Case(case_id, requirements, description, reference={},
                outputs=[(name, name, "density-json" if name.endswith(".json") else "bytes", []) for name in outputs],
                files=files, hefesto={"args": HEFESTO_TCL_ARGS, "requires_commands": [requires]},
                capture_blocked=blocked)


def wired_cases() -> list[Case]:
    regen = {"steps": ["fillgen run chip.gds", "paint a metal2 wire", "fillgen status", "fillgen run chip.gds",
                       "undo", "fillgen status"],
             "expected": ["fill cell chip_fill_pattern and 1 tile", "stale", "chip_fill_pattern replaced in one "
                          "undo group", "current", "previous fill restored", "stale"],
             "source": "hand oracle (spec: Fill output and regeneration, Fill staleness)"}
    boundary = {"nobound": {"boundary_source": "bbox"},
                "twobound": {"boundary_source": "prBoundary", "warning": "prBoundary and EdgeSeal differ"},
                "source": "hand oracle (spec: Density boundary selection)"}
    tt = ("the Tiny Tapeout precheck (tt-support-tools 9d13ff3e, not pinned in pins.toml yet) runs on Hefesto's "
          "x/99 and x/28 fill outputs in the round-3 replay job; there is no reference tool run to capture")
    return [
        oracle_case("TAPEOUT-FILL-09", ["Fill output and regeneration", "Fill staleness"], "Regenerate after an "
                    "edit, then undo: fill cell replaced, stale flag, undo restores (hand oracle).",
                    {"chip.gds": blocked_chip("chip", (0.0, 0.0, 700.0, 700.0), [square(350.0, 350.0, 12.0)]),
                     "oracle.json": json.dumps(regen, indent=2) + "\n"}, ["status.txt"],
                    "hand oracle (design D16: native); replayed by the unit-level test of FILLCELL task 7.1"),
        oracle_case("TAPEOUT-FILL-11", ["Fill recipe registry"], "TAPEOUT-FILL-01 input filled with gds_layers "
                    "x99 and x28, then the Tiny Tapeout precheck layer check on each output (Q-TAPEOUT-9).",
                    {"oracle.json": json.dumps({"layer_maps": ["x99", "x28"], "check": "tt precheck layer check",
                                                "source": "deck run on Hefesto output (round 3)"}, indent=2) + "\n"},
                    ["precheck.txt"], tt),
        oracle_case("TAPEOUT-FILL-DEN-08", ["Density boundary selection"], "A sky130 top with no boundary layer "
                    "and no FIXED_BBOX; an IHP top whose prBoundary and EdgeSeal differ: boundary source and "
                    "warning in the JSON (hand oracle).",
                    {**boundary_chips(), "oracle.json": json.dumps(boundary, indent=2) + "\n"},
                    ["nobound.json", "twobound.json"], "hand oracle (design D16: native)", requires="density"),
        oracle_case("TAPEOUT-FILL-DEN-09", ["Density report"], "TAPEOUT-FILL-DEN-03's layout: Hefesto's JSON "
                    "report, windows in row-major order with the values of the captured DEN-03 report.",
                    {"oracle.json": json.dumps({"from": "TAPEOUT-FILL-DEN-03 expected/chip.check_density.log",
                                                "check": "windows y then x; values equal to the report's",
                                                "source": "hand oracle (spec: Density report)"}, indent=2) + "\n"},
                    ["chip.json"], "hand oracle (design D16: native): expected/chip.json is derived from "
                    "TAPEOUT-FILL-DEN-03's captured report once REPORT (task 6.6) fixes the JSON layout",
                    requires="density"),
    ]


def _with_external(case: Case, external: dict) -> Case:
    case.externals.append(external)
    return case


def all_cases() -> list[Case]:
    cases = [*fill_script_cases(), *density_script_cases(), *klayout_cases(), *wired_cases()]
    golden_inputs = {"TAPEOUT-FILL-11": "TAPEOUT/cases/TAPEOUT-FILL-01/input/chip.gds",
                     "TAPEOUT-FILL-DEN-09": "TAPEOUT/cases/TAPEOUT-FILL-DEN-03/input/chip.gds"}
    for case in cases:
        if case.id in golden_inputs:
            _with_external(case, {"source": "golden", "path": golden_inputs[case.id], "to": "chip.gds"})
    return cases


# --- the Tcl cases (casegen: Magic and hefesto-cli run the same script) -------------------------------

GDS_TECH = {"source": "pdk", "path": "sky130A/libs.tech/magic/sky130A-GDS.tech", "to": "sky130A-GDS.tech"}
SESSION = ["drc off", "crashbackups stop", "locking disable"]
GF_FILL = (("difffill", "filldiff"), ("polyfill", "fillpoly"), ("met1fill", "fillm1"), ("met2fill", "fillm2"),
           ("met3fill", "fillm3"), ("met4fill", "fillm4"), ("met5fill", "fillm5"))


def box(rect: Rect) -> str:
    return "box values " + " ".join(f"{c:g}um" for c in rect)


def paint(layer: str, *rects: Rect) -> list[str]:
    return [cmd for rect in rects for cmd in (box(rect), f"paint {layer}")]


# TAPEOUT-FILL-03 keeps every fill layer but met1 out of the tile, so the case is about the met1 channels.
FILL03_BLOCKS = ("DIFFBLOCK", "POLYBLOCK", "LIBLOCK", "MET2BLOCK", "MET3BLOCK", "MET4BLOCK", "MET5BLOCK")


def wafflefill_spec() -> casegen.Spec:
    channels = [(10.0, 10.0, 40.0, 90.0), (41.5, 10.0, 60.0, 90.0), (62.0, 10.0, 75.0, 90.0), (79.0, 10.0, 90.0, 90.0)]
    cmds = [*SESSION, "tech load input/sky130A-GDS.tech -noprompt", "tech unlock *", "scalegrid 1 2", "snap internal",
            "load fill03", *paint("COMMENT", (0.0, 0.0, 100.0, 100.0)),
            *(cmd for block in FILL03_BLOCKS for cmd in paint(block, (0.0, 0.0, 100.0, 100.0))),
            *paint("MET1", *channels),
            "cif ostyle wafflefill()", "gds datestamp 0", "gds write fill03"]
    return casegen.Spec("TAPEOUT-FILL-03", CAPABILITY, [REQ_WAFFLE], "wafflefill variant () on a 100 um tile with met1 "
                        "obstructions leaving 1.5, 2 and 4 um channels (every other fill layer blocked).", cmds,
                        outputs=["fill03.gds"],
                        output_comparators={"fill03.gds": "stream-geometry"},
                        # gds datestamp 0 fixes the creation dates only; the modification dates are the run's.
                        output_masks={"fill03.gds": ["gds-mod-dates"]}, external=[dict(GDS_TECH)],
                        driver=DRIVER)


def metfill_spec(case_id: str, cell: str, description: str, drawn: list[str]) -> casegen.Spec:
    fill = f"{cell}_fill"
    cmds = [*SESSION, "tech load input/gf180mcuD.tech -noprompt", "snap internal", f"load {cell}", *drawn,
            *paint("comment", (0.0, 0.0, 100.0, 100.0)), "cif ostyle metfill",
            *(f"cif paint {layer} {ftype} {fill}" for layer, ftype in GF_FILL), f"load {fill}", f"save {fill}"]
    return casegen.Spec(case_id, CAPABILITY, ["gf180mcu metfill style"], description, cmds, outputs=[f"{fill}.mag"],
                        output_comparators={f"{fill}.mag": "polygon-set"},
                        external=pdk_tech_externals("gf180mcu", "gf180mcuD"), driver=DRIVER)


def coverage_spec() -> casegen.Spec:
    windows = [(0.0, 0.0, 70.0, 70.0), (100.0, 0.0, 170.0, 70.0), (200.0, 0.0, 270.0, 70.0), (300.0, 0.0, 370.0, 70.0)]
    measure = [cmd for window in windows for cmd in (box(window), "cif list coverage m1_all box")]
    cmds = [*SESSION, "tech load input/sky130A.tech -noprompt", "snap internal", "load den01",
            *paint("metal1", (100.0, 0.0, 135.0, 70.0), (200.0, 0.0, 270.0, 70.0)),
            box(windows[3]), "splitpaint ne metal1", "cif ostyle density", *measure,
            "load den01_empty", box(windows[0]), "cif list coverage m1_all box"]
    return casegen.Spec("TAPEOUT-FILL-DEN-01", CAPABILITY, ["Window coverage measurement"], "cif list coverage m1_all "
                        "box on 70 um windows: empty, half, full, a split (non-Manhattan) tile, an empty cell.",
                        cmds, external=list(SKY130_TECH_EXTERNALS), driver=DRIVER)


def tcl_specs() -> list[casegen.Spec]:
    return [
        wafflefill_spec(),
        metfill_spec("TAPEOUT-FILL-05", "fill05", "gf180mcuD metfill on an empty 100 um top (comment layer only): "
                     "cif paint of every fill layer into fill05_fill.", []),
        metfill_spec("TAPEOUT-FILL-06", "fill06", "gf180mcuD metfill on a 100 um top with a metal1 and a metal2 "
                     "block: the obstructions in the painted fill.",
                     [*paint("metal1", (30.0, 30.0, 50.0, 50.0)), *paint("metal2", (50.0, 50.0, 70.0, 70.0))]),
        coverage_spec(),
    ]


# --- writing, checking, CI ----------------------------------------------------------------------------

def write_all(golden: Path = GOLDEN) -> list[Path]:
    roots = [write_case(case, golden / AREA / "cases") for case in all_cases()]
    roots += [casegen.write(spec, golden) for spec in tcl_specs()]
    return roots


def case_ids() -> list[str]:
    return sorted([c.id for c in all_cases()] + [s.id for s in tcl_specs()])


def _tree(root: Path) -> dict[str, Path]:
    return {str(p.relative_to(root)): p for p in sorted(root.rglob("*"))
            if p.is_file() and "expected" not in p.relative_to(root).parts}


def check(golden: Path = GOLDEN) -> list[str]:
    """The differences between the committed case directories and a fresh write (expected/ excluded)."""
    problems = []
    with tempfile.TemporaryDirectory(prefix="tapeout-fill-cases-") as tmp:
        write_all(Path(tmp))
        for case_id in case_ids():
            fresh, committed = _tree(Path(tmp) / AREA / "cases" / case_id), _tree(golden / AREA / "cases" / case_id)
            for name in sorted(set(fresh) | set(committed)):
                if name not in fresh or name not in committed:
                    problems.append(f"{case_id}/{name}: {'not written' if name not in fresh else 'not committed'}")
                elif not filecmp.cmp(fresh[name], committed[name], shallow=False):
                    problems.append(f"{case_id}/{name}: differs")
    return problems


# --- deviations.toml: captured cases whose Hefesto side does not replay yet --------------------------

DEVIATIONS = GOLDEN / "deviations.toml"
DEV_BEGIN = ("# --- BEGIN M13 TAPEOUT fill deferrals "
             "(generated by tools/golden/authoring/tapeout_fill_cases.py --deviations) ---")
DEV_END = "# --- END M13 TAPEOUT fill deferrals ---"
MILESTONE = "M13"
DEV_REASON = ("captured from the reference (m13-tapeout-fill design D16, gate G1); hefesto-cli answers "
              "CORE-NOTIMPL-011 for fillgen and density until SKYFILL, RULES, REPORT and COMMANDS land "
              "(tasks 5, 6.3-6.6, 9): the owning workstream drops this deferral when the case replays")
# Captured cases whose replay passes. The Tcl cases (FILL-03, -05, -06, DEN-01) replay since round 1;
# the stepped-check cases DEN-02, -03, -05 (Q-TAPEOUT-138), the precheck case DEN-06 and the gf180mcu
# rule list DEN-10 since round 2 (RULES, REPORT, COMMANDS); the too-small log DEN-04 since the round-2
# review fix (Q-TAPEOUT-247, magic-compat ON); the sky130 tiled fill cases FILL-01, -02 and -04 since round 3
# (SKYFILL, `fillgen run <layout>`).
REPLAYED: set[str] = {"TAPEOUT-FILL-01", "TAPEOUT-FILL-02", "TAPEOUT-FILL-04",
                      "TAPEOUT-FILL-03", "TAPEOUT-FILL-05", "TAPEOUT-FILL-06", "TAPEOUT-FILL-DEN-01",
                      "TAPEOUT-FILL-DEN-02", "TAPEOUT-FILL-DEN-03", "TAPEOUT-FILL-DEN-04", "TAPEOUT-FILL-DEN-05",
                      "TAPEOUT-FILL-DEN-06", "TAPEOUT-FILL-DEN-10"}


def deferred_cases() -> list[Case]:
    """The captured (not capture_blocked) cases that do not replay yet."""
    return [c for c in all_cases() if not c.capture_blocked and c.id not in REPLAYED]


# Why a captured case still does not replay; DEV_REASON for the others.
CASE_REASONS = {
    "TAPEOUT-FILL-DEN-07": ("captured from the reference; LBE.i, Slt.i_* and the missing (0, 0) window follow the "
                            "deck since 2026-12-31 (Q-TAPEOUT-248); left: the deck reports a window exactly at its "
                            "bound (M1Fil.k at 0.75) as a violation, the native rules do not (Q-TAPEOUT-341, "
                            "proposed)"),
}


# Captured cases that differ from the reference by a decision, not a missing feature: the decisions behind the
# difference and why. TAPEOUT-FILL-08: Hefesto keeps fill off the "no fill over" instance (Q-TAPEOUT-49, spec
# "Analog block protected"), where the reference fills over it; outside the instance box every layer equals the
# reference (round 3 local replay: per layer the rectangles outside the box are the same set, none inside).
DECIDED = {
    "TAPEOUT-FILL-08": (["Q-TAPEOUT-49"],
                        "the instance analog_blk_0 is marked 'no fill over' on the Hefesto side (HEFESTO_NOFILL, "
                        "Q-TAPEOUT-49), so Hefesto places no fill shape that overlaps its box while the reference "
                        "fills over it; the fill outside the box, the fillblock patch included, equals the "
                        "reference's"),
}


def deviation_entry(case: Case) -> str:
    outputs = ", ".join(f'"{name}"' for name, _source, _comparator, _masks in case.outputs)
    if case.id in DECIDED:
        decisions, why = DECIDED[case.id]
        listed = ", ".join(f'"{d}"' for d in decisions)
        return "\n".join([f"[{case.id}]", f"decisions = [{listed}]", f"outputs = [{outputs}]",
                          f'reason = "{why}"']) + "\n"
    reason = CASE_REASONS.get(case.id, DEV_REASON)
    return "\n".join([f"[{case.id}]", f'deferred = "{MILESTONE}"', f"outputs = [{outputs}]",
                      f'reason = "{reason}"']) + "\n"


def deviation_block() -> str:
    entries = [deviation_entry(case) for case in sorted(deferred_cases(), key=lambda c: c.id)]
    return DEV_BEGIN + "\n\n" + "\n".join(entries) + "\n" + DEV_END + "\n"


def update_deviations(path: Path = DEVIATIONS) -> None:
    text = path.read_text(encoding="utf-8")
    block = deviation_block()
    if DEV_BEGIN in text:
        head, rest = text.split(DEV_BEGIN, 1)
        tail = rest.split(DEV_END, 1)[1].lstrip("\n")
        text = head + block + (("\n" + tail) if tail else "")
    else:
        text = text.rstrip("\n") + "\n\n" + block
    path.write_text(text, encoding="utf-8")


def capturable() -> list[str]:
    return [c.id for c in all_cases() if not c.capture_blocked] + [s.id for s in tcl_specs()]


def dispatch_command() -> str:
    dirs = " ".join(f"tests/golden/{AREA}/cases/{case_id}" for case_id in sorted(capturable()))
    return f'gh workflow run golden-capture.yml --ref <branch> -f mode=capture -f cases="{dirs}"'


# The pinned-script smoke of task 4.1, run in the capture image before the capture.
SMOKE = (f"python3 {OPEN_PDKS}/generate_fill.py -help; echo \"generate_fill.py -help: exit $?\"; "
         f"cd /work/empty && python3 {OPEN_PDKS}/check_density.py empty.gds; echo \"check_density.py: exit $?\"; "
         f"cat {SCRIPTS}/*/PIN; sha256sum {OPEN_PDKS}/*.py; klayout -v")


def smoke(image: str, work: Path) -> int:
    """generate_fill.py -help and check_density.py on an empty 700 µm layout (boundary only) in the image."""
    empty = work / "empty"
    empty.mkdir(parents=True, exist_ok=True)
    (empty / "empty.gds").write_bytes(gds_file("empty", [gds_rect(SKY_BOUND, (0.0, 0.0, 700.0, 700.0))]))
    pdk = Path(os.environ.get("HEFESTO_PDK_ROOT", REPO / ".cache" / "pdks"))
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    from goldenlib.external import pdk_set_root  # noqa: PLC0415
    tree = pdk_set_root("sky130") / "sky130A"
    argv = ["docker", "run", "--rm", "--network=none", "--user", f"{os.getuid()}:{os.getgid()}",
            "-e", "PDK_ROOT=/pdk", "-e", "PDK=sky130A", "-e", "HOME=/tmp", "-v", f"{work}:/work", "-v",
            f"{tree}:/pdk/sky130A:ro", "-w", "/work", image, "sh", "-c", SMOKE]
    print(f"smoke (PDK tree {tree}, root {pdk}):", flush=True)
    return subprocess.run(argv, check=False).returncode


def to_capture(case_dir: Path) -> bool:
    """A case capture.py would capture: no expected/provenance.json and no ``capture_blocked``."""
    manifest = case_dir / "case.toml"
    if (case_dir / "expected" / "provenance.json").is_file() or not manifest.is_file():
        return False
    return not tomllib.loads(manifest.read_text(encoding="utf-8")).get("capture_blocked")


def ci_capture(cases_file: Path, image: str) -> int:
    """golden-capture.yml's TAPEOUT fill step: the smoke, then capture.py on the selected TAPEOUT-FILL cases
    without expected/, their new expected/ files copied into golden-expected/ for the artifact."""
    selected = [line.strip() for line in cases_file.read_text(encoding="utf-8").splitlines()
                if Path(line.strip()).name.startswith(PREFIX)
                and to_capture(REPO / line.strip())]
    if not selected:
        print("no TAPEOUT-FILL case without expected/ selected")
        return 0
    with tempfile.TemporaryDirectory(prefix="tapeout-fill-smoke-", dir=REPO) as tmp:
        status = smoke(image, Path(tmp))
    env = {**os.environ, "SOURCE_DATE_EPOCH": subprocess.run(["git", "log", "-1", "--format=%ct"], cwd=REPO,
                                                              capture_output=True, text=True).stdout.strip()}
    proc = subprocess.run([sys.executable, str(REPO / "tools/golden/capture.py"), "--runner", "container", "--image",
                           image, "--only-missing", *selected], cwd=REPO, env=env, check=False)
    collect_expected(selected)
    return status or proc.returncode


def collect_expected(selected: list[str]) -> None:
    out = REPO / "golden-expected"
    for case_dir in selected:
        expected = REPO / case_dir / "expected"
        if expected.is_dir():
            shutil.copytree(expected, out / case_dir / "expected", dirs_exist_ok=True)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--check", action="store_true", help="fail when the committed cases differ from a fresh write")
    action.add_argument("--dispatch", action="store_true", help="print the golden-capture.yml dispatch command")
    action.add_argument("--deviations", action="store_true", help="rewrite the deviations.toml deferral block")
    action.add_argument("--ci-capture", type=Path, metavar="CASES_TXT", help="golden-capture.yml: smoke and capture")
    parser.add_argument("--image", default="hefesto-golden:ci")
    args = parser.parse_args(argv)
    if args.check:
        problems = check()
        print("\n".join(problems) or f"{len(case_ids())} TAPEOUT fill cases: no difference")
        return 1 if problems else 0
    if args.dispatch:
        print(dispatch_command())
        return 0
    if args.deviations:
        update_deviations()
        return 0
    if args.ci_capture:
        return ci_capture(args.ci_capture, args.image)
    for root in write_all():
        print(root.relative_to(REPO))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the COLLAB golden cases of tests/golden/COLLAB/CASES.md (m10-diff-collab design D12; task 10.1).

The capability hefesto-collaboration-and-diff is native: Magic has no diff, merge or sync. Two kinds of case
are written under ``tests/golden/COLLAB/cases/<id>/``, each with ``case.toml``, ``README.md`` (the oracle in
words) and ``input/oracle.json`` (the same as data):

Magic-referenced cases (gate G1-MAGIC, captured in CI only by golden-capture.yml, step "COLLAB")
    COLLAB-SAVE-01..05: Magic 8.3.694 loads a cell and saves it unedited (``cd input; load <cell>; save
    <cell>``, so the file is written where it was read); the reference is the saved bytes, and Hefesto must
    write the same bytes and report an empty ``diff`` against the input. COLLAB-XOR-01..04: Magic flattens
    version A into a fresh cell (``flatten -nolabels xorres``) and runs ``xor -nolabels xorres`` from version
    B (commands/CmdTZ.c ``CmdXor``: B's paint is copied into ``xorres`` with a paint table where equal types
    cancel); the reference is ``xorres.mag``. ``collab_json.py area`` then checks that Hefesto's added and
    removed areas per type equal it. hefesto-cli replays the same ``input/commands.tcl``.
Hand-oracle cases (no Magic reference: ``capture_blocked``)
    COLLAB-DIFF-01..11, COLLAB-MRG-01..10 and COLLAB-GIT-01..03: the input cells (``a.mag``/``b.mag`` for a
    diff, ``base.mag``/``ours.mag``/``theirs.mag`` for a merge), the command to run and the expected result
    worked out from the spec scenarios. ``[hefesto] replayed_by`` names the task whose tests replay them.

The min tech is ``drctest`` (tools/golden/authoring/drctest.tech, the PLUGIN and DRC areas' synthetic
technology): planes well, active, metal1, via1, metal2; one internal unit = 1 lambda = 0.01 um, so 1 um is 100
lambda. sky130A cases read the pinned open_pdks tech files (and the standard-cell ``inv``) as ``[[external]]``
inputs, never committed. COLLAB-DIFF-10's 2^20 + 5 rectangles are not committed either: ``input/generate.json``
holds the parameters and ``--generate COLLAB-DIFF-10 DIR`` writes ``b.mag``.

Usage:
    python3 tools/golden/authoring/collab_cases.py                 # write every case (never expected/)
    python3 tools/golden/authoring/collab_cases.py --check         # fail when the committed files differ
    python3 tools/golden/authoring/collab_cases.py --not-authored  # CASES.md rows left out, with the reason
    python3 tools/golden/authoring/collab_cases.py --dispatch      # the golden-capture.yml dispatch command
    python3 tools/golden/authoring/collab_cases.py --generate COLLAB-DIFF-10 DIR   # the large generated side
    python3 tools/golden/authoring/collab_cases.py --ci-capture cases.txt --image hefesto-golden:ci
"""
from __future__ import annotations

import argparse
import filecmp
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from casegen import GOLDEN, HEADER, REPO, _output_block, _toml_list, _toml_str  # noqa: E402
from common import SKY130_TECH_EXTERNALS  # noqa: E402

DRIVER = "collab_cases.py"
AREA = "COLLAB"
CASES = GOLDEN / AREA / "cases"
CAPABILITY = "hefesto-collaboration-and-diff"
DRCTEST = Path(__file__).resolve().parent / "drctest.tech"
MAGIC_REF = "Magic 8.3.694 @ fc5daa9e, headless, captured in CI only (golden-capture.yml, gate G1-MAGIC)"

R_DIFF = "Structural layout diff"
R_VISUAL = "Visual diff"
R_GIT = "Git-friendly workflow"
R_LIMITS = "Diff and merge input limits"

TS = 1700000000          # the cells' header timestamp
CHILD_TS = 1690000000    # the child cells' timestamp (and the use blocks' copy of it)
UM = 100                 # lambda per um in drctest (1 lambda = 0.01 um)

# drctest's paint types in technology order: the order Magic writes the paint sections in.
TYPE_ORDER = ("nwell", "pwell", "ndiffusion", "pdiffusion", "polysilicon", "ntransistor", "ptransistor",
              "ndcontact", "pdcontact", "polycontact", "metal1", "via", "m1contact", "metal2")
# sky130A's types used here, in its technology order.
SKY130_ORDER = ("locali", "metal1", "via1", "metal2", "via2", "metal3")


# ---- .mag text -----------------------------------------------------------------------------------------

def _rect_key(rect: tuple) -> tuple:
    """Magic's tile order within a section: top first, then left (the reader does not depend on it)."""
    return (-rect[3], rect[0], -rect[1], rect[2])


def paint_lines(paint: dict[str, list[tuple]], order: tuple[str, ...] = TYPE_ORDER) -> list[str]:
    """``<< type >>`` sections in technology order; a 5-tuple is a ``tri`` record with its corner."""
    lines = []
    for name in sorted(paint, key=order.index):
        lines.append(f"<< {name} >>")
        for shape in sorted(paint[name], key=_rect_key):
            record = "tri" if len(shape) == 5 else "rect"
            lines.append(" ".join([record, *(str(v) for v in shape)]))
    return lines


@dataclass(frozen=True)
class Use:
    child: str
    id: str
    transform: tuple[int, ...] = (1, 0, 0, 0, 1, 0)
    box: tuple[int, int, int, int] = (0, 0, 0, 0)
    timestamp: int = CHILD_TS
    array: tuple[int, ...] | None = None
    locked: bool = False

    def lines(self) -> list[str]:
        out = [f"use {self.child} {'*' if self.locked else ' '}{self.id}"]
        if self.array:
            out.append("array " + " ".join(str(v) for v in self.array))
        out += [f"timestamp {self.timestamp}", "transform " + " ".join(str(v) for v in self.transform),
                "box " + " ".join(str(v) for v in self.box)]
        return out


def mag(paint: dict[str, list[tuple]] | None = None, uses: list[Use] | None = None, labels: list[str] | None = None,
        elements: list[str] | None = None, properties: list[str] | None = None, *, tech: str = "drctest",
        timestamp: int = TS, magscale: str | None = None, order: tuple[str, ...] = TYPE_ORDER) -> str:
    """A ``.mag`` file in the writer's section order (cell-file-format "Overall file grammar")."""
    lines = ["magic", f"tech {tech}", *([f"magscale {magscale}"] if magscale else []), f"timestamp {timestamp}"]
    lines += paint_lines(paint or {}, order)
    for use in sorted(uses or [], key=lambda u: u.id):
        lines += use.lines()
    for title, records in (("labels", labels), ("elements", elements), ("properties", properties)):
        if records:
            lines += [f"<< {title} >>", *records]
    return "\n".join([*lines, "<< end >>"]) + "\n"


# The min-tech inverter used as a child: diffusions split by the gates, an output strap 140 wide (so that a
# 1 um move overlaps itself), bounding box (0,0)-(140,100).
INV_PAINT = {
    "ndiffusion": [(0, 10, 15, 30), (25, 10, 40, 30)],
    "pdiffusion": [(0, 60, 15, 90), (25, 60, 40, 90)],
    "polysilicon": [(15, 90, 25, 100), (15, 30, 25, 60), (15, 0, 25, 10)],
    "ntransistor": [(15, 10, 25, 30)],
    "ptransistor": [(15, 60, 25, 90)],
    "metal1": [(0, 40, 140, 50)],
}
INV_BOX = (0, 0, 140, 100)
INV_MAG = mag(INV_PAINT, timestamp=CHILD_TS)
TOP_PAINT = {"metal2": [(0, 120, 300, 130)]}   # the parent's own strap, unchanged in every version


def inv_use(use_id: str = "inv_0", dx: int = 0, dy: int = 0, timestamp: int = CHILD_TS) -> Use:
    return Use("inv", use_id, (1, 0, dx, 0, 1, dy), INV_BOX, timestamp)


def top_with(*uses: Use, timestamp: int = TS) -> str:
    return mag(TOP_PAINT, list(uses), timestamp=timestamp)


def rect_area(rects: list[tuple]) -> int:
    """The area of a union of rectangles (coordinate compression; the authoring check of the XOR oracles)."""
    xs = sorted({v for r in rects for v in (r[0], r[2])})
    area = 0
    for xa, xb in zip(xs, xs[1:]):
        spans = sorted((r[1], r[3]) for r in rects if r[0] <= xa and r[2] >= xb)
        covered, end = 0, None
        for low, high in spans:
            if end is None or low > end:
                covered, end = covered + high - low, high
            elif high > end:
                covered, end = covered + high - end, high
        area += covered * (xb - xa)
    return area


def xor_area(a: list[tuple], b: list[tuple]) -> int:
    """|A xor B| = |A| + |B| - 2 |A and B| = 2 |A or B| - |A| - |B|."""
    return 2 * rect_area(a + b) - rect_area(a) - rect_area(b)


def moved(rects: list[tuple], dx: int) -> list[tuple]:
    return [(r[0] + dx, r[1], r[2] + dx, r[3]) for r in rects]


def git_blob(text: str) -> str:
    """The object id git gives a file's content (``git hash-object``), for the diff driver's arguments."""
    data = text.encode()
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()  # noqa: S324 (git's object id)


# ---- case model ----------------------------------------------------------------------------------------

@dataclass
class MagicCase:
    id: str
    requirements: list[str]
    description: str
    commands: list[str]                  # after the tech load (and Magic runs each in `catch`)
    outputs: list[tuple[str, str, list[str]]]   # (name under expected/, source in the work dir, masks)
    files: dict[str, str]                # input/ files
    expected: list[str]                  # the oracle in words
    data: dict = field(default_factory=dict)    # the oracle as values (input/oracle.json "data")
    tech: str = "drctest"
    externals: list[dict] = field(default_factory=list)
    requires: list[str] = field(default_factory=list)
    replayed_by: str = "golden replay (replay.py) of the captured case, task 4.6"


@dataclass
class HandCase:
    id: str
    requirements: list[str]
    description: str
    files: dict[str, str]
    steps: list[str]
    expected: list[str]
    replayed_by: str
    data: dict = field(default_factory=dict)
    reference: str = "hand oracle from the spec scenarios and design D6/D7 (no Magic reference: native capability)"


FREESANS = {"source": "magic-sys", "path": "graphics/FreeSans.pt3", "to": "FreeSans.pt3"}


def tech_externals(tech: str) -> list[dict]:
    return SKY130_TECH_EXTERNALS if tech == "sky130A" else []


def tech_files(tech: str) -> dict[str, str]:
    return {} if tech == "sky130A" else {"drctest.tech": DRCTEST.read_text(encoding="utf-8")}


def tcl(case: MagicCase) -> str:
    head = [f"tech load input/{case.tech} -noprompt", "drc off"]
    body = [f"# {case.id}: {case.description} (Magic reference; hefesto-cli replays the same script)",
            f"# Generated by tools/golden/authoring/{DRIVER}."]
    body += [f"catch {{{line}}}" for line in [*head, *case.commands]] + ["quit -noprompt"]
    return "\n".join(body) + "\n"


def save_commands(cell: str) -> list[str]:
    """Load and save unedited where the file lives (input/), so the saved bytes replace the read ones."""
    return ["cd input", f"load {cell}", f"save {cell}"]


def xor_commands() -> list[str]:
    """Version A flattened into a fresh cell, then B XOR-painted into it (commands/CmdTZ.c CmdXor)."""
    return ["addpath input", "load a", "flatten -nolabels xorres", "load b", "xor -nolabels xorres",
            "load xorres", "save xorres"]


# ---- COLLAB-SAVE ----------------------------------------------------------------------------------------

def save_02_files() -> dict[str, str]:
    array_use = Use("inv", "inv_0", (1, 0, 0, 0, 1, 0), INV_BOX, CHILD_TS, array=(0, 2, 150, 0, 1, 110))
    locked = Use("inv", "inv_1", (-1, 0, 600, 0, 1, 0), INV_BOX, CHILD_TS, locked=True)
    top = mag({"metal2": [(0, -20, 440, -10)]}, [array_use, locked])
    return {"inv.mag": INV_MAG, "arr.mag": top}


SAVE_03_LABELS = [
    "rlabel metal1 0 0 0 0 0 point",
    "rlabel metal1 s 10 10 20 20 3 sticky_east",
    "rlabel metal2 30 0 40 10 6 plain_sw",
    "flabel metal1 30 30 40 40 0 FreeSans 64 90 0 0 rotated_90",
    "flabel metal2 s 50 50 60 60 1 FreeSans 80 0 8 -8 sticky_font_offset",
    "rlabel metal1 s 0 90 100 100 1 VDD",
    "port 1 nsew power bidirectional",
    "rlabel metal1 s 0 0 100 10 5 GND",
    "port 2 nsew ground bidirectional abutment",
    "rlabel metal2 70 0 80 10 0 IN",
    "port 3 e signal input",
    "flabel metal2 90 0 100 10 0 FreeSans 64 0 0 0 OUT",
    "port 4 w signal output",
    "rlabel metal2 0 50 10 60 0 CLK",
    "port 5 ns clock input",
    "rlabel metal1 0 20 10 30 0 TRI",
    "port 6 nsew default tristate",
    "rlabel metal1 0 40 10 50 0 FT",
    "port 7 nsew analog feedthrough feedthrough",
    "rlabel metal2 90 90 100 100 0 RING",
    "port 8 nsew signal default ring",
    "rlabel metal2 80 80 90 90 0 BARE",
    "port 9 nsew",
]

SAVE_04_PROPERTIES = [
    "string FIXED_BBOX 0 0 40 20",
    "string LEFclass CORE",
    "string LEFsite unit",
    "dimension PITCH 4 6",
    "integer COUNT 3",
    "string parameter m=1 w=2",
    "string zzz last value",
]

SAVE_05 = mag({"locali": [(0, 0, 100, 60)],
               "metal1": [(0, 0, 100, 60), (100, 0, 160, 60, "nw")],
               "via1": [(20, 15, 50, 45)],
               "metal2": [(0, 0, 100, 60)],
               "via2": [(15, 10, 55, 50)],
               "metal3": [(0, 0, 100, 60), (0, 60, 60, 120, "sw")]},
              tech="sky130A", magscale="1 2", order=SKY130_ORDER)


def save_cases() -> list[MagicCase]:  # noqa: PLR0915 (a table)
    req = [R_GIT]
    inv_ext = {"source": "pdk", "path": "sky130A/libs.ref/sky130_fd_sc_hd/mag/sky130_fd_sc_hd__inv_1.mag",
               "to": "inv.mag"}
    no_op = "Hefesto's unedited save of the same input writes the same bytes, and `diff` of input and output " \
            "reports no layout difference (Scenario \"No-op save\")"
    return [
        MagicCase("COLLAB-SAVE-01", req, "sky130A inv (sky130_fd_sc_hd__inv_1 as installed): load inv; save inv, unedited",
                  save_commands("inv"), [("inv.mag", "input/inv.mag", [])], {},
                  ["the reference is the bytes Magic writes for `save inv` (the PDK cell staged as input/inv.mag "
                   "from the pinned sky130 set; magscale 1 2, flabels in FreeSans, ports, MASKHINTS_* properties)",
                   no_op], tech="sky130A", externals=[inv_ext, FREESANS],
                  data={"cell": "inv", "source": inv_ext["path"]}),
        MagicCase("COLLAB-SAVE-02", req, "min tech: a cell with a 3 x 2 array of inv and a locked instance; unedited save",
                  save_commands("arr"), [("arr.mag", "input/arr.mag", [])], save_02_files(),
                  ["the reference is the bytes Magic writes for `save arr`: one `use inv  inv_0` block with "
                   "`array 0 2 150 0 1 110` (3 columns 150 apart, 2 rows 110 apart) and one locked `use inv *inv_1` "
                   "(transform -1 0 600 0 1 0); the use timestamps equal inv's header timestamp, so no stamp "
                   "mismatch changes them", no_op],
                  data={"cell": "arr", "array": [0, 2, 150, 0, 1, 110], "locked": "inv_1"}),
        MagicCase("COLLAB-SAVE-03", req, "min tech: labels of every kind (point, sticky, rotated, font, ports with "
                  "use, class and shape); unedited save",
                  save_commands("lab"), [("lab.mag", "input/lab.mag", [])],
                  {"lab.mag": mag({"metal1": [(0, 0, 100, 100)], "metal2": [(0, 0, 100, 100)]}, labels=SAVE_03_LABELS)},
                  ["the reference is the bytes Magic writes for `save lab`: the 14 labels in file order, flabels "
                   "with font FreeSans, size, rotation and offset as read, and each port record as Magic writes it "
                   "back (uses signal, analog, power, ground, clock, default; classes input, output, tristate, "
                   "bidirectional, feedthrough, default; shapes abutment, ring, feedthrough; a bare `port 9 nsew`)",
                   no_op], externals=[FREESANS],
                  data={"cell": "lab", "labels": 14, "ports": 9}),
        MagicCase("COLLAB-SAVE-04", req, "min tech: properties (string, dimension, integer) and a magscale 1 2 header; "
                  "unedited save",
                  save_commands("prop"), [("prop.mag", "input/prop.mag", [])],
                  {"prop.mag": mag({"metal1": [(0, 0, 21, 10)]}, properties=SAVE_04_PROPERTIES, magscale="1 2")},
                  ["the reference is the bytes Magic writes for `save prop`: the metal1 rectangle 0 0 21 10 is "
                   "10.5 lambda wide, so the file keeps `magscale 1 2` (cell-file-format \"Writer header and scale "
                   "reduction\"); the properties as Magic writes them back (sorted by key, FIXED_BBOX and PITCH as "
                   "scaled dimensions)", no_op],
                  data={"cell": "prop", "magscale": [1, 2], "properties": len(SAVE_04_PROPERTIES)}),
        MagicCase("COLLAB-SAVE-05", req, "sky130A: stacked via1/via2 contacts and tri records; unedited save",
                  save_commands("stack"), [("stack.mag", "input/stack.mag", [])], {"stack.mag": SAVE_05},
                  ["the reference is the bytes Magic writes for `save stack`: via1 (20,15)-(50,45) inside via2 "
                   "(15,10)-(55,50) is a stacked contact on the metal2 plane, written under its residues `via1` and "
                   "`via2` (cell-file-format \"Writer paint sections\"); the metal1 `tri 100 0 160 60 nw` and metal3 "
                   "`tri 0 60 60 120 sw` records as Magic writes its split tiles", no_op], tech="sky130A",
                  data={"cell": "stack", "magscale": [1, 2], "stacked": {"via1": [20, 15, 50, 45], "via2": [15, 10, 55, 50]}}),
    ]


# ---- COLLAB-XOR ------------------------------------------------------------------------------------------

def xor_case(case_id: str, description: str, files: dict[str, str], areas: dict[str, int | float],
             expected: list[str], tech: str = "drctest", residues: dict[str, list[str]] | None = None,
             scope: str = "cell") -> MagicCase:
    residue_arg = ",".join(f"{c}={'+'.join(r)}" for c, r in (residues or {}).items())
    check = "python3 tools/golden/compare/collab_json.py area expected/xorres.mag <report.json>" + \
            "".join(f" --residue {c}={'+'.join(r)}" for c, r in (residues or {}).items())
    expected = [*expected, f"the area check: `hefesto-cli diff -scope {scope} -json report.json input/a.mag "
                f"input/b.mag`, then `{check}` (comparator collab-xor-area{':' + residue_arg if residue_arg else ''})"]
    data = {"xor_area_lambda2": areas, "scope": scope, "residues": residues or {}}
    return MagicCase(case_id, [R_DIFF], description, xor_commands(), [("xorres.mag", "xorres.mag", ["mag-timestamp"])],
                     files, expected, data=data, tech=tech,
                     requires=["flatten", "xor"],
                     replayed_by="golden replay (replay.py) of xorres.mag and the collab_json area check, task 4.6")


def xor_03_areas() -> dict[str, int]:
    return {name: xor_area(rects, moved(rects, UM)) for name, rects in sorted(INV_PAINT.items())}


def xor_cases() -> list[MagicCase]:  # noqa: PLR0915 (a table)
    strap = [(15, 15, 45, 45), (115, 15, 145, 45), (215, 15, 245, 45)]
    xor02 = {name: mag({"metal1": [(0, 0, 400, 60)], "via1": vias, "metal2": [(0, 0, 400, 60)]},
                       tech="sky130A", magscale="1 2", order=SKY130_ORDER)
             for name, vias in (("a.mag", strap), ("b.mag", [strap[0], strap[2]]))}
    return [
        xor_case("COLLAB-XOR-01", "min tech: metal1 (0,0)-(10,10) versus (5,0)-(15,10); Magic xor into a fresh cell",
                 {"a.mag": mag({"metal1": [(0, 0, 10, 10)]}), "b.mag": mag({"metal1": [(5, 0, 15, 10)]})},
                 {"metal1": 100},
                 ["xorres.mag holds metal1 (0,0)-(5,10) and (10,0)-(15,10), 100 lambda^2, and no other type",
                  "Hefesto: metal1 removed (0,0)-(5,10), added (10,0)-(15,10) (Scenario \"Paint XOR on one type\")"]),
        xor_case("COLLAB-XOR-02", "sky130A: the middle via1 of a metal1/metal2 strap removed; Magic xor",
                 xor02, {"metal1": 225, "metal2": 225},
                 ["xorres.mag holds metal1 and metal2 at (115,15)-(145,45) in half-lambda units (magscale 1 2), "
                  "225 lambda^2 each, and no via1: on each plane B's residue painted over A's via1 is a differing "
                  "type, so the residue stays (CmdXor's XOR paint table)",
                  "Hefesto (tech-free, per written type; the inputs paint metal1 and metal2 under the vias): via1 "
                  "removed (115,15)-(145,45), 225 lambda^2; mapped onto its residues metal1 and metal2 the areas "
                  "equal Magic's"], tech="sky130A", residues={"via1": ["metal1", "metal2"]}),
        xor_case("COLLAB-XOR-03", "min tech: instance inv_0 moved by 1 um (100 lambda); flat scope; Magic xor of the "
                 "flattened tops",
                 {"inv.mag": INV_MAG, "a.mag": top_with(inv_use()), "b.mag": top_with(inv_use(dx=UM))},
                 xor_03_areas(),
                 ["xorres.mag holds, per type, inv's paint at x+0 XOR inv's paint at x+100 (the parent's metal2 strap "
                  "is the same in both and cancels): every type but metal1 is narrower than 100 lambda, so its XOR "
                  "is twice its area; metal1 (0,40)-(140,50) and (100,40)-(240,50) overlap on 40 lambda, so its XOR "
                  "is (0,40)-(100,50) and (140,40)-(240,50), 2000 lambda^2",
                  "Hefesto at scope flat: the same areas as the union of added and removed per type; no instance "
                  "is reported at scope flat (Requirement \"Structural layout diff\", Scopes)"], scope="flat"),
        xor_case("COLLAB-XOR-04", "min tech: metal1 tri 0 0 10 10 nw changed to ne; Magic xor",
                 {"a.mag": mag({"metal1": [(0, 0, 10, 10, "nw")]}), "b.mag": mag({"metal1": [(0, 0, 10, 10, "ne")]})},
                 {"metal1": 50},
                 ["nw covers y >= x and ne covers y >= 10 - x on (0,0)-(10,10); they cross at (5,5)",
                  "xorres.mag holds metal1 on the left quarter (0,0)-(0,10)-(5,5) and the right quarter "
                  "(10,0)-(10,10)-(5,5), 25 lambda^2 each, 50 lambda^2 in all (as Magic writes its split tiles)",
                  "Hefesto: metal1 removed [0,0,5,5,\"nw\"] and [0,5,5,10,\"sw\"], added [5,0,10,5,\"ne\"] and "
                  "[5,5,10,10,\"se\"] (right triangles, area w*h/2), 25 lambda^2 each side"]),
    ]


# ---- COLLAB-DIFF -----------------------------------------------------------------------------------------

def diff_step(scope: str = "cell", extra: str = "", a: str = "input/a.mag", b: str = "input/b.mag") -> str:
    flags = f"-scope {scope} " if scope != "cell" else ""
    return f"hefesto-cli diff {flags}{extra}-json report.json {a} {b}"


def diff_case(case_id: str, description: str, files: dict[str, str], steps: list[str], expected: list[str],
              data: dict, requirements: list[str] | None = None, replayed_by: str = "") -> HandCase:
    return HandCase(case_id, requirements or [R_DIFF], description, files, steps, expected,
                    replayed_by or "the DIFF workstream's tests of task 4.2-4.8 through hefesto-cli diff", data)


def diff_07_files() -> dict[str, str]:
    inv_a, inv_b = mag({"metal1": [(0, 0, 10, 10)]}, timestamp=CHILD_TS), \
        mag({"metal1": [(0, 0, 10, 20)]}, timestamp=CHILD_TS + 100)
    buf = mag({"metal1": [(0, 0, 20, 10)]}, timestamp=CHILD_TS + 100)
    top_a = mag(TOP_PAINT, [Use("inv", "inv_0", box=(0, 0, 10, 10))])
    top_b = mag(TOP_PAINT, [Use("inv", "inv_0", box=(0, 0, 10, 20), timestamp=CHILD_TS + 100),
                            Use("buf", "buf_0", (1, 0, 40, 0, 1, 0), (0, 0, 20, 10), CHILD_TS + 100)],
                timestamp=TS + 100)
    return {"a/top.mag": top_a, "a/inv.mag": inv_a, "b/top.mag": top_b, "b/inv.mag": inv_b, "b/buf.mag": buf}


DIFF_07_EXPECTED = [
    "cells sorted by name: `buf` added (only in b); `inv` changed: metal1 added (0,10)-(10,20), addedArea 100, "
    "nothing removed; `top` changed: instance `buf_0` added (child buf, transform 1 0 40 0 1 0)",
    "inv_0's use timestamp and box in top differ (inv changed): metadata only, listed with -metadata; the "
    "header timestamps differ: metadata only",
    "scale [1, 1] (no magscale on any side); truncated false; hefesto-cli exits 1 (differences)",
]

DIFF10_COUNT = 2 ** 20 + 5
DIFF10_PARAMS = {"type": "metal1", "count": DIFF10_COUNT, "columns": 1024, "pitch": 4, "size": 2,
                 "rule": "rectangle i is (x, y, x+size, y+size) with x = (i % columns) * pitch and "
                         "y = (i // columns) * pitch, for i in 0..count-1; written top first like Magic"}


def diff10_rects() -> list[tuple[int, int, int, int]]:
    p = DIFF10_PARAMS
    return [((i % p["columns"]) * p["pitch"], (i // p["columns"]) * p["pitch"],
             (i % p["columns"]) * p["pitch"] + p["size"], (i // p["columns"]) * p["pitch"] + p["size"])
            for i in range(p["count"])]


def write_diff10(directory: Path) -> Path:
    """Write COLLAB-DIFF-10's generated side ``b.mag`` (about 20 MB) into ``directory``."""
    directory.mkdir(parents=True, exist_ok=True)
    target = directory / "b.mag"
    target.write_text(mag({"metal1": diff10_rects()}), encoding="utf-8", newline="")
    return target


def diff_cases() -> list[HandCase]:  # noqa: PLR0915 (a table)
    a01, b01 = top_with(inv_use()), top_with(inv_use(dx=UM))
    moved_text = "inv_0 transform 1 0 0 0 1 0 -> 1 0 100 0 1 0"
    driver_args = ["top.mag", "input/a.mag", git_blob(a01), "100644", "input/b.mag", git_blob(b01), "100644"]
    label = "rlabel metal1 0 0 10 10 0 VDD"
    port_a = ["rlabel metal1 0 0 10 10 0 A", "port 1 nsew signal input"]
    return [
        diff_case("COLLAB-DIFF-01", "instance inv_0 moved by 1 um (100 lambda in the min tech)",
                  {"a.mag": a01, "b.mag": b01, "inv.mag": INV_MAG}, [diff_step()],
                  ["one instance change: inv_0 `moved`, from transform [1,0,0,0,1,0] to [1,0,100,0,1,0] "
                   "(1 um = 100 lambda: drctest has 1 lambda = 0.01 um)",
                   "no paint, label, property or element change in the parent (Scenario \"Moved instance\"); "
                   "hefesto-cli exits 1 (differences)"],
                  {"instances": [{"id": "inv_0", "change": "moved", "from": [1, 0, 0, 0, 1, 0],
                                  "to": [1, 0, 100, 0, 1, 0]}], "paint": [], "exit": 1}),
        diff_case("COLLAB-DIFF-02", "inv_0 renamed inv_7, same child and transform",
                  {"a.mag": a01, "b.mag": top_with(inv_use("inv_7")), "inv.mag": INV_MAG}, [diff_step()],
                  ["one `renamed` instance change from inv_0 to inv_7 and no added or removed instance (Scenario "
                   "\"Renamed instance\", Q-COLLAB-4: inv_7 is the unique unmatched id with the same child, "
                   "transform and array)"],
                  {"instances": [{"id": "inv_7", "change": "renamed", "from": "inv_0", "to": "inv_7"}], "exit": 1}),
        diff_case("COLLAB-DIFF-03", "only the header and the use block timestamps differ; with and without -metadata",
                  {"a.mag": a01, "b.mag": top_with(inv_use(timestamp=CHILD_TS + 100), timestamp=TS + 100),
                   "inv.mag": INV_MAG},
                  [diff_step(), diff_step(extra="-metadata ").replace("report.json", "report-metadata.json")],
                  ["without -metadata: no layout difference, the cell's status `same`, empty text output, "
                   "hefesto-cli exits 0 (Scenario \"Only timestamps differ\")",
                   f"with -metadata: the cell timestamp {TS} -> {TS + 100} and inv_0's use timestamp "
                   f"{CHILD_TS} -> {CHILD_TS + 100} are listed under `metadata`; still no layout difference, exit 0"],
                  {"exit": 0, "metadata": {"timestamp": [TS, TS + 100], "inv_0.timestamp": [CHILD_TS, CHILD_TS + 100]}}),
        diff_case("COLLAB-DIFF-04", "magscale 1 2 rect 0 0 4 4 versus no magscale rect 0 0 2 2 (metal1)",
                  {"a.mag": mag({"metal1": [(0, 0, 4, 4)]}, magscale="1 2"), "b.mag": mag({"metal1": [(0, 0, 2, 2)]})},
                  [diff_step()],
                  ["no paint difference: both are metal1 (0,0)-(2,2) lambda (Scenario \"Different magscale\")",
                   "common grid: A's unit is 1/2 lambda, B's 1 lambda, so the common unit is "
                   "gcd(1,1)/lcm(2,1) = 1/2 lambda: `scale` [1, 2] (design D5)",
                   "the magscale line differs: metadata only; hefesto-cli exits 0"],
                  {"scale": [1, 2], "paint": [], "exit": 0}),
        diff_case("COLLAB-DIFF-05", "two labels with equal text, type and rectangle on one side, one on the other",
                  {"a.mag": mag({"metal1": [(0, 0, 10, 10)]}, labels=[label, label]),
                   "b.mag": mag({"metal1": [(0, 0, 10, 10)]}, labels=[label])},
                  [diff_step()],
                  ["one label removed: key (VDD, metal1, (0,0)-(10,10)) has multiplicity 2 in a and 1 in b; the "
                   "first matches the first, the second has no partner (Q-COLLAB-5)", "no paint change; exit 1"],
                  {"labels": [{"change": "removed", "text": "VDD", "type": "metal1", "box": [0, 0, 10, 10]}],
                   "exit": 1}),
        diff_case("COLLAB-DIFF-06", "port class changed; property value changed; element added",
                  {"a.mag": mag({"metal1": [(0, 0, 10, 10)]}, labels=port_a, properties=["string FOO bar"]),
                   "b.mag": mag({"metal1": [(0, 0, 10, 10)]}, labels=[port_a[0], "port 1 nsew signal output"],
                                elements=["rectangle box1 white 0 0 10 10"], properties=["string FOO baz"])},
                  [diff_step()],
                  ["labels: one `changed` port, key (A, port 1): class input -> output",
                   "properties: FOO changed, bar -> baz", "elements: box1 added (rectangle, style white, (0,0)-(10,10))",
                   "no paint or instance change; exit 1"],
                  {"labels": [{"change": "changed", "key": ["A", 1], "class": ["input", "output"]}],
                   "properties": [{"change": "changed", "name": "FOO", "from": "bar", "to": "baz"}],
                   "elements": [{"change": "added", "name": "box1"}], "exit": 1}),
        diff_case("COLLAB-DIFF-07", "hierarchy: child inv changes, child buf is added (scope hier)",
                  diff_07_files(), [diff_step("hier", a="input/a/top.mag", b="input/b/top.mag")],
                  DIFF_07_EXPECTED,
                  {"cells": [{"name": "buf", "status": "added"},
                             {"name": "inv", "status": "changed", "paint": {"metal1": {"added": [[0, 10, 10, 20]],
                                                                                        "addedArea": 100}}},
                             {"name": "top", "status": "changed", "instances": [{"id": "buf_0", "change": "added"}]}],
                   "exit": 1}),
        diff_case("COLLAB-DIFF-08", "the JSON report of COLLAB-DIFF-07 on Linux x86_64, Linux aarch64 and macOS arm64",
                  diff_07_files(), [diff_step("hier", a="input/a/top.mag", b="input/b/top.mag"),
                                    "collab_json.py exact <report of the first leg> <report of each other leg>"],
                  ["the three legs write byte-identical report.json (two-space indentation, LF, keys in schema 1 "
                   "order; design D6)", *DIFF_07_EXPECTED[:1]],
                  {"legs": ["linux-x86_64", "linux-aarch64", "macos-arm64"], "comparator": "collab-json (exact)"},
                  replayed_by="the cross-platform digest of task 4.5 (ci.yml legs) with collab_json.py exact"),
        diff_case("COLLAB-DIFF-09", "three difference regions (0,50)-(10,60), (40,50)-(50,60), (0,0)-(10,10)",
                  {"a.mag": mag(), "b.mag": mag({"metal1": [(0, 0, 10, 10), (40, 50, 50, 60), (0, 50, 10, 60)]})},
                  [diff_step(), "next difference three times from the start (the overlay view model)"],
                  ["three regions (8-connected components, none touching), ordered by box top descending, then "
                   "left ascending: (0,50)-(10,60), then (40,50)-(50,60), then (0,0)-(10,10) (Scenario \"Region "
                   "order\"); b.mag lists them in another order on purpose"],
                  {"regions": [[0, 50, 10, 60], [40, 50, 50, 60], [0, 0, 10, 10]]},
                  requirements=[R_VISUAL], replayed_by="the regions test of task 4.4 and the overlay view model, 11.3"),
        diff_case("COLLAB-DIFF-10", "2^20 + 5 separate metal1 changes (b.mag generated, not committed)",
                  {"a.mag": mag(), "generate.json": json.dumps(DIFF10_PARAMS, indent=2) + "\n"},
                  [f"python3 tools/golden/authoring/{DRIVER} --generate COLLAB-DIFF-10 <dir>   # writes <dir>/b.mag",
                   diff_step(b="<dir>/b.mag")],
                  [f"b.mag has {DIFF10_COUNT} metal1 squares 2 x 2 on a 4-lambda pitch, 1024 per row: no two touch, "
                   "so each is one change (and under the 2^22 rectangles-per-side limit)",
                   "the report lists exactly 2^20 = 1048576 metal1 `added` rectangles, `truncated` is true, and a "
                   "COLLAB-LIMIT diagnostic names the limit \"Reported changes per category\" and its value 2^20 "
                   "(Scenario \"Too many changes\"); a.mag is empty, so nothing is removed"],
                  {"listed": 2 ** 20, "truncated": True, "generated": "b.mag", "parameters": DIFF10_PARAMS},
                  requirements=[R_LIMITS], replayed_by="the limit tests of tasks 3.4 and 4.5 (the test generates b.mag)"),
        diff_case("COLLAB-DIFF-11", "hefesto-cli diff --git-driver with git's seven arguments on COLLAB-DIFF-01",
                  {"a.mag": a01, "b.mag": b01, "inv.mag": INV_MAG},
                  ["hefesto-cli diff --git-driver " + " ".join(driver_args)],
                  ["git's arguments are path, old-file, old-hex, old-mode, new-file, new-hex, new-mode (the hex are "
                   "`git hash-object` of a.mag and b.mag)",
                   "stdout: the header `diff --hefesto a/top.mag b/top.mag`, then one line for the cell `top`: "
                   f"category instances, change moved, {moved_text} (design D6 text form)",
                   "exit 0 (git treats a non-zero exit of an external diff as a failure; task 4.8)"],
                  {"argv": driver_args, "header": "diff --hefesto a/top.mag b/top.mag", "exit": 0},
                  requirements=[R_GIT]),
    ]


# ---- COLLAB-MRG ------------------------------------------------------------------------------------------

def merge_step(tech: bool = True) -> str:
    flag = "--tech input/drctest.tech " if tech else ""
    return f"hefesto-cli merge {flag}input/base.mag input/ours.mag input/theirs.mag top.mag"


def merge_case(case_id: str, description: str, sides: tuple[str, str, str], expected: list[str], data: dict,
               extra: dict[str, str] | None = None, tech: bool = True, requirements: list[str] | None = None) -> HandCase:
    files = {"base.mag": sides[0], "ours.mag": sides[1], "theirs.mag": sides[2], **(extra or {})}
    if tech:
        files.update(tech_files("drctest"))
    return HandCase(case_id, requirements or [R_GIT], description, files, [merge_step(tech)], expected,
                    "the MERGE workstream's tests of tasks 5.1-5.6 through hefesto-cli merge", data)


def mrg_cases() -> list[HandCase]:  # noqa: PLR0915 (a table)
    common = {"metal1": [(0, 20, 30, 30)]}
    m1 = lambda *rects: {"metal1": list(rects)}  # noqa: E731
    label_a = "rlabel metal1 0 0 10 10 0 A"
    sidecar = "top.mag.conflicts.json (beside the merged path, git's %P; Q-COLLAB-26)"
    return [
        merge_case("COLLAB-MRG-01", "min tech: branches painting metal1 in disjoint regions",
                   (mag(common), mag({"metal1": [*common["metal1"], (0, 0, 10, 10)]}),
                    mag({"metal1": [*common["metal1"], (20, 0, 30, 10)]})),
                   ["ours.mag is rewritten with metal1 (0,20)-(30,30), (0,0)-(10,10) and (20,0)-(30,10); no conflict, "
                    "no sidecar, exit 0 (Scenario \"Automatic merge\")"],
                   {"exit": 0, "metal1": [[0, 20, 30, 30], [0, 0, 10, 10], [20, 0, 30, 10]]}),
        merge_case("COLLAB-MRG-02", "ndiffusion (0,0)-(10,10) versus pdiffusion (5,0)-(15,10) on an empty base",
                   (mag(), mag({"ndiffusion": [(0, 0, 10, 10)]}), mag({"pdiffusion": [(5, 0, 15, 10)]})),
                   ["one paint conflict on plane `active` with box (5,0)-(10,10): both types are on the active plane "
                    "and the changed areas overlap with positive area (Scenario \"Same-plane conflict across types\")",
                    "result: ours' ndiffusion (0,0)-(10,10) kept, theirs' pdiffusion applied outside the conflict, "
                    "(10,0)-(15,10) (design D7 step 3)",
                    f"{sidecar} written (schema 1, cell, conflicts: kind paint, plane active, box [5,0,10,10]); one "
                    "line on stderr; exit 1"],
                   {"exit": 1, "conflicts": [{"kind": "paint", "plane": "active", "box": [5, 0, 10, 10]}],
                    "ndiffusion": [[0, 0, 10, 10]], "pdiffusion": [[10, 0, 15, 10]]}),
        merge_case("COLLAB-MRG-03", "metal1 (0,0)-(10,10) versus (10,0)-(20,10) on an empty base",
                   (mag(), mag(m1((0, 0, 10, 10))), mag(m1((10, 0, 20, 10)))),
                   ["touching edges do not conflict: the result has metal1 (0,0)-(20,10), written as one rectangle "
                    "`rect 0 0 20 10`; exit 0 (Scenario \"Touching edits merge\")"],
                   {"exit": 0, "metal1": [[0, 0, 20, 10]]}),
        merge_case("COLLAB-MRG-04", "only the cell timestamps differ: 1700000100 versus 1700000200",
                   (mag(m1((0, 0, 10, 10)), timestamp=TS), mag(m1((0, 0, 10, 10)), timestamp=TS + 100),
                    mag(m1((0, 0, 10, 10)), timestamp=TS + 200)),
                   ["the result has `timestamp 1700000200` (the larger, Q-COLLAB-11) and metal1 (0,0)-(10,10); no "
                    "conflict; exit 0 (Scenario \"Timestamps never conflict\")"],
                   {"exit": 0, "timestamp": TS + 200}),
        merge_case("COLLAB-MRG-05", "the same instance moved differently on both sides",
                   (top_with(inv_use()), top_with(inv_use(dx=UM)), top_with(inv_use(dy=UM))),
                   ["one instance conflict on key inv_0 (ours moved it by (100,0), theirs by (0,100)); the result "
                    "keeps ours: transform 1 0 100 0 1 0; sidecar written; exit 1"],
                   {"exit": 1, "conflicts": [{"kind": "instance", "key": "inv_0"}], "inv_0": [1, 0, 100, 0, 1, 0]},
                   extra={"inv.mag": INV_MAG}),
        merge_case("COLLAB-MRG-06", "a label removed on one side and changed on the other",
                   (mag(m1((0, 0, 10, 10)), labels=[label_a]), mag(m1((0, 0, 10, 10))),
                    mag(m1((0, 0, 10, 10)), labels=["rlabel metal1 0 0 10 10 3 A"])),
                   ["one label conflict on key (A, metal1, (0,0)-(10,10)): ours removed it, theirs changed its position "
                    "0 -> 3 (east); the result keeps ours (no label A); sidecar written; exit 1"],
                   {"exit": 1, "conflicts": [{"kind": "label", "key": ["A", "metal1", [0, 0, 10, 10]]}]}),
        merge_case("COLLAB-MRG-07", "sides with different tech lines (drctest versus scmos)",
                   (mag(m1((0, 0, 10, 10))), mag(m1((0, 0, 10, 10), (20, 0, 30, 10))),
                    mag(m1((0, 0, 10, 10), (0, 20, 10, 30)), tech="scmos")),
                   ["conflict `technology` (Q-COLLAB-12): nothing is merged automatically, the result is ours "
                    "(metal1 (0,0)-(10,10) and (20,0)-(30,10), tech drctest); sidecar written; exit 1"],
                   {"exit": 1, "conflicts": [{"kind": "technology"}], "result": "ours"}),
        merge_case("COLLAB-MRG-08", "no hefesto.project, technology not in the PDK store, no --tech",
                   (mag(m1((0, 0, 10, 10))), mag(m1((0, 0, 10, 10), (20, 0, 30, 10))),
                    mag(m1((0, 0, 10, 10), (0, 20, 10, 30)))),
                   ["run in a directory with no hefesto.project up to the repository root and a PDK store that has "
                    "no `drctest` (Q-COLLAB-14): conflict `no-technology`, the result is ours; sidecar written; exit 1"],
                   {"exit": 1, "conflicts": [{"kind": "no-technology"}], "result": "ours"}, tech=False),
        merge_case("COLLAB-MRG-09", "sides with different magscale lines, disjoint edits",
                   (mag(m1((0, 0, 10, 10))),
                    mag(m1((0, 0, 20, 20), (41, 0, 61, 20)), magscale="1 2"),
                    mag(m1((0, 0, 10, 10), (0, 20, 10, 30)))),
                   ["the three sides are merged in the common grid of 1/2 lambda (ours has magscale 1 2): ours adds "
                    "(20.5,0)-(30.5,10) lambda, theirs adds (0,20)-(10,30) lambda; no conflict; exit 0",
                    "the result is written by the writer with its own reducer: ours' edge at 20.5 lambda keeps "
                    "`magscale 1 2`, so metal1 is written in half-lambda units as (0,0)-(20,20), (41,0)-(61,20) and "
                    "(0,40)-(20,60) (cell-file-format \"Writer header and scale reduction\")"],
                   {"exit": 0, "magscale": [1, 2], "metal1": [[0, 0, 20, 20], [41, 0, 61, 20], [0, 40, 20, 60]]},
                   requirements=[R_GIT, R_DIFF]),
        merge_case("COLLAB-MRG-10", "ours unchanged from a Magic-written base; theirs adds metal2",
                   (mag(m1((0, 0, 10, 10))), mag(m1((0, 0, 10, 10))),
                    mag({"metal1": [(0, 0, 10, 10)], "metal2": [(0, 0, 10, 10)]}, timestamp=TS + 100)),
                   ["base and ours are byte-identical and in Magic's canonical form (one rectangle per section, the "
                    "writer's section order); the result bytes equal theirs.mag exactly (timestamp 1700000100, the "
                    "larger); exit 0 (task 5.4)"],
                   {"exit": 0, "result_bytes": "theirs.mag"}),
    ]


# ---- COLLAB-GIT ------------------------------------------------------------------------------------------

SH_HEAD = ["#!/bin/sh", "# SPDX-License-Identifier: Apache-2.0", "# Copyright 2026 The Hefesto Authors",
           f"# Generated by tools/golden/authoring/{DRIVER}. Run by the real-git CI job of task 10.4 from the case",
           "# directory, with HEFESTO_CLI set to hefesto-cli and the runner's git on PATH.", "set -eu",
           'cli="${HEFESTO_CLI:-hefesto-cli}"', 'case_dir="$(pwd)"', 'work="$(mktemp -d "${TMPDIR:-/tmp}/hefesto-git.XXXXXX")"',
           'git_q() { git -c user.name=golden -c user.email=golden@example.invalid -c init.defaultBranch=main "$@"; }']

GIT_01 = [*SH_HEAD, 'git_q init -q "$work/repo"', 'cd "$work/repo"',
          '"$cli" git setup > "$work/first.txt"', "cp .gitattributes .gitignore \"$work/\"",
          'git config --local --list | grep hefesto > "$work/config.txt"',
          '"$cli" git setup > "$work/second.txt"', 'git config --local --list | grep hefesto > "$work/config2.txt"',
          'cmp .gitattributes "$work/.gitattributes"', 'cmp .gitignore "$work/.gitignore"',
          'cmp "$work/config.txt" "$work/config2.txt"', 'echo "work: $work"']

GIT_02 = [*SH_HEAD, 'git_q init -q "$work/repo"', 'cd "$work/repo"', '"$cli" git setup',
          'cp "$case_dir/input/v1.mag" top.mag', "git_q add -A", 'git_q commit -q -m "base"',
          "git_q branch theirs", 'cp "$case_dir/input/v2_ours.mag" top.mag', 'git_q commit -q -am "ours"',
          'git_q diff HEAD~1 -- top.mag > "$work/diff.txt"', "git_q checkout -q theirs",
          'cp "$case_dir/input/v3_theirs.mag" top.mag', 'git_q commit -q -am "theirs"', "git_q checkout -q main",
          'status=0; git_q merge -q --no-edit theirs || status=$?', 'echo "$status" > "$work/merge-exit.txt"',
          'cp top.mag "$work/merged.mag"', 'echo "work: $work"']

GIT_03 = [*SH_HEAD, 'git_q init -q "$work/repo"', 'cd "$work/repo"', 'cp "$case_dir/input/top.mag" top.mag',
          "git_q add -A", 'git_q commit -q -m "base"', 'cp "$case_dir/input/fsmonitor.sh" "$work/fsmonitor.sh"',
          'chmod +x "$work/fsmonitor.sh"', 'git config core.fsmonitor "$work/fsmonitor.sh"',
          'export HEFESTO_FSMONITOR_MARKER="$work/marker"',
          "# The desktop git service (task 6.2) lists top.mag's history; its probe is HEFESTO_GIT_LOG_PROBE.",
          '"${HEFESTO_GIT_LOG_PROBE:?the git service log probe of task 6.2}" "$work/repo" top.mag > "$work/log.txt"',
          'test ! -e "$work/marker"',
          "# Control: plain git status runs the configured fsmonitor, so the marker proves the script is live.",
          'git status > /dev/null 2>&1 || true', 'test -e "$work/marker"', 'echo "work: $work"']

FSMONITOR = "\n".join(["#!/bin/sh", "# Repository-configured fsmonitor: writes a marker when run (COLLAB-GIT-03).",
                       ': > "${HEFESTO_FSMONITOR_MARKER:?}"', "exit 1"]) + "\n"


def git_cases() -> list[HandCase]:
    base = {"metal1": [(0, 20, 30, 30)]}
    v1, v2 = mag(base), mag({"metal1": [*base["metal1"], (0, 0, 10, 10)]}, timestamp=TS + 100)
    v3 = mag({"metal1": [*base["metal1"], (20, 0, 30, 10)]}, timestamp=TS + 200)
    sh = lambda lines: "\n".join(lines) + "\n"  # noqa: E731
    return [
        HandCase("COLLAB-GIT-01", [R_GIT], "runner git: hefesto-cli git setup twice in a fresh repository",
                 {"steps.sh": sh(GIT_01)}, ["sh input/steps.sh"],
                 ["first run: `.gitattributes` gets `*.mag diff=hefesto merge=hefesto`, `.gitignore` gets "
                  "`.hefesto/workspace.json`, `.git/config` gets the diff driver (hefesto-cli diff --git-driver) and "
                  "the merge driver (hefesto-cli merge %O %A %B %P); each change is printed",
                  "second run: no file changes (the cmp lines of steps.sh) and nothing is printed as changed "
                  "(Q-COLLAB-16)"],
                 "the setup tests of task 5.8 and the real-git CI job of task 10.4",
                 {"gitattributes": "*.mag diff=hefesto merge=hefesto", "gitignore": ".hefesto/workspace.json",
                  "merge_driver_args": "%O %A %B %P"}, reference="runner git (CI job of task 10.4) and the spec text"),
        HandCase("COLLAB-GIT-02", [R_GIT], "runner git: scripted three-commit history; git diff and git merge through "
                 "the drivers", {"v1.mag": v1, "v2_ours.mag": v2, "v3_theirs.mag": v3, "steps.sh": sh(GIT_02)},
                 ["sh input/steps.sh"],
                 ["`git diff HEAD~1 -- top.mag` prints `diff --hefesto a/top.mag b/top.mag` and one line: metal1 "
                  "added (0,0)-(10,10) in lambda (the text form of design D6)",
                  "`git merge theirs` runs the merge driver: exit 0, no conflict, top.mag has metal1 (0,20)-(30,30), "
                  "(0,0)-(10,10) and (20,0)-(30,10) and timestamp 1700000200 (as COLLAB-MRG-01 and -04)"],
                 "the real-git CI job of task 10.4",
                 {"merge_exit": 0, "metal1": [[0, 20, 30, 30], [0, 0, 10, 10], [20, 0, 30, 10]], "timestamp": TS + 200},
                 reference="runner git (CI job of task 10.4) and the hand oracle"),
        HandCase("COLLAB-GIT-03", [R_GIT], "core.fsmonitor points at a script that writes a marker; the desktop git "
                 "service lists a cell's log", {"top.mag": v1, "fsmonitor.sh": FSMONITOR, "steps.sh": sh(GIT_03)},
                 ["sh input/steps.sh"],
                 ["no marker file after the git service lists top.mag's log: every call runs with "
                  "core.fsmonitor=false and an empty hooks path (design D9; Scenario \"Repository configuration "
                  "cannot run code\")", "control: a plain `git status` in the same repository creates the marker"],
                 "the git service test of task 6.2 and the real-git CI job of task 10.4",
                 {"marker": False}, reference="runner git (CI job of task 10.4) and the spec text"),
    ]


# ---- writing, checking -----------------------------------------------------------------------------------

NOT_AUTHORED = {
    "COLLAB-DIFF-12": "bench input: bench/collab generates the two 10^6-rectangle versions (task 12.1); a time and "
                      "memory gate in perf.yml, not a golden case",
    "COLLAB-MLOAD-01..04": "G2-LOAD (task 10.5): their inputs are Hefesto's merge results of COLLAB-MRG-01..04, "
                           "which exist once the MERGE workstream lands",
    "COLLAB-SET-01": "hefesto-settings \"Project files\": a settings unit test of task 7.1, no layout input",
    "COLLAB-SYNC-01..02": "document sync: view-model tests with a test file-versions service (tasks 8.2, 8.4)",
}


def readme(case_id: str, title: str, reference: str, expected: list[str], replayed_by: str,
           steps: list[str] | None = None) -> str:
    out = [f"# {case_id}", "", title, "", f"Reference: {reference}.", ""]
    if steps:
        out += ["Steps:", "", *[f"    {s}" for s in steps], ""]
    out += ["Expected (the oracle):", "", *[f"- {e}" for e in expected], "", f"Checked by: {replayed_by}.", "",
            f"Generated by tools/golden/authoring/{DRIVER}; edit the generator, not this file.", ""]
    return "\n".join(out)


def oracle_json(case_id: str, reference: str, steps: list[str], expected: list[str], replayed_by: str,
                requirements: list[str], data: dict) -> str:
    oracle = {"case": case_id, "reference": reference, "steps": steps, "expected": expected,
              "replayed_by": replayed_by, "requirements": requirements, "data": data}
    return json.dumps(oracle, indent=2) + "\n"


def _externals_toml(externals: list[dict]) -> str:
    return "".join("\n[[external]]\n" + "".join(f"{k} = {_toml_str(v)}\n" for k, v in ext.items())
                   for ext in externals)


def magic_toml(case: MagicCase) -> str:
    lines = [HEADER, "#", f"# {case.id} ({AREA}/CASES.md). Inputs only: expected/ is written by capture.py in CI",
             f"# (golden-capture.yml, step COLLAB; gate G1-MAGIC). Generated by tools/golden/authoring/{DRIVER}.",
             "# Magic and hefesto-cli both run input/commands.tcl; README.md and input/oracle.json hold the oracle.", "",
             "schema = 1", f"id = {_toml_str(case.id)}", f"area = {_toml_str(AREA)}",
             f"capability = {_toml_str(CAPABILITY)}", f"requirements = {_toml_list(case.requirements)}",
             'tool = "magic"', f"description = {_toml_str(case.description)}", "",
             "[reference]", 'script = "input/commands.tcl"', "",
             "[hefesto]", 'args = ["--no-log", "--diagnostics=magic", "--magic", "-dnull", "-noconsole", "-norc", '
             '"input/commands.tcl"]', f"requires_commands = {_toml_list(case.requires)}"]
    text = "\n".join(lines) + "\n" + _externals_toml([*tech_externals(case.tech), *case.externals])
    for name, source, masks in case.outputs:
        text += _output_block(name, source, "bytes", masks)
    return text


def magic_files(case: MagicCase) -> dict[str, str]:
    steps = [f"magic -dnull -noconsole input/commands.tcl  ({'; '.join(case.commands)})"]
    files = {"case.toml": magic_toml(case), "input/commands.tcl": tcl(case),
             "input/oracle.json": oracle_json(case.id, MAGIC_REF, steps, case.expected, case.replayed_by,
                                              case.requirements, case.data),
             "README.md": readme(case.id, case.description, MAGIC_REF, case.expected, case.replayed_by, steps)}
    files.update({f"input/{name}": text for name, text in {**tech_files(case.tech), **case.files}.items()})
    return files


def hand_toml(case: HandCase) -> str:
    lines = [HEADER, "#", f"# {case.id} ({AREA}/CASES.md). Hand oracle: README.md and input/oracle.json.",
             f"# Generated by tools/golden/authoring/{DRIVER}.", "",
             "schema = 1", f"id = {_toml_str(case.id)}", f"area = {_toml_str(AREA)}",
             f"capability = {_toml_str(CAPABILITY)}", f"requirements = {_toml_list(case.requirements)}",
             'tool = "magic"', f"description = {_toml_str(case.description)}",
             f"capture_blocked = {_toml_str(case.reference)}", "",
             "[reference]", "", "[hefesto]", f"replayed_by = {_toml_str(case.replayed_by)}"]
    return "\n".join(lines) + "\n" + _output_block("oracle.json", "oracle.json", "bytes", [])


def hand_files(case: HandCase) -> dict[str, str]:
    files = {"case.toml": hand_toml(case),
             "input/oracle.json": oracle_json(case.id, case.reference, case.steps, case.expected, case.replayed_by,
                                              case.requirements, case.data),
             "README.md": readme(case.id, case.description, case.reference, case.expected, case.replayed_by,
                                 case.steps)}
    files.update({f"input/{name}": text for name, text in case.files.items()})
    return files


def magic_cases() -> list[MagicCase]:
    return [*save_cases(), *xor_cases()]


def hand_cases() -> list[HandCase]:
    return [*diff_cases(), *mrg_cases(), *git_cases()]


def all_files() -> dict[str, dict[str, str]]:
    out = {c.id: magic_files(c) for c in magic_cases()}
    out.update({c.id: hand_files(c) for c in hand_cases()})
    return out


def write_all(cases_dir: Path = CASES) -> list[Path]:
    """Write every case; expected/ is never touched."""
    written = []
    for case_id, files in sorted(all_files().items()):
        for rel, text in sorted(files.items()):
            target = cases_dir / case_id / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(text, encoding="utf-8", newline="")
            written.append(target)
    return written


def check(cases_dir: Path = CASES) -> list[str]:
    """Differences between the committed cases and a fresh write."""
    problems = []
    with tempfile.TemporaryDirectory() as tmp:
        fresh = Path(tmp)
        write_all(fresh)
        for path in sorted(p for p in fresh.rglob("*") if p.is_file()):
            rel = path.relative_to(fresh)
            other = cases_dir / rel
            if not other.is_file() or not filecmp.cmp(path, other, shallow=False):
                problems.append(f"tests/golden/{AREA}/cases/{rel}: differs from a fresh write")
        if cases_dir.is_dir():
            for path in sorted(p for p in cases_dir.rglob("*") if p.is_file()):
                rel = path.relative_to(cases_dir)
                if "expected" not in rel.parts and not (fresh / rel).is_file():
                    problems.append(f"tests/golden/{AREA}/cases/{rel}: not written by {DRIVER}")
    return problems


# ---- CI capture (golden-capture.yml, step COLLAB) --------------------------------------------------------

def to_capture(case_dir: Path) -> bool:
    manifest = case_dir / "case.toml"
    if (case_dir / "expected" / "provenance.json").is_file() or not manifest.is_file():
        return False
    return not tomllib.loads(manifest.read_text(encoding="utf-8")).get("capture_blocked")


def dispatch_command() -> str:
    dirs = " ".join(f"tests/golden/{AREA}/cases/{c.id}" for c in magic_cases() if to_capture(CASES / c.id))
    return f'gh workflow run golden-capture.yml --ref <branch> -f mode=capture -f cases="{dirs}"'


def collect_expected(selected: list[str]) -> list[str]:
    out, digests = REPO / "golden-expected", []
    for case_dir in selected:
        expected = REPO / case_dir / "expected"
        if not expected.is_dir():
            continue
        shutil.copytree(expected, out / case_dir / "expected", dirs_exist_ok=True)
        for path in sorted(p for p in expected.rglob("*") if p.is_file() and p.name != "provenance.json"):
            digests.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(REPO)}")
    return digests


def ci_capture(cases_file: Path, image: str) -> int:
    """The COLLAB step: capture.py on the selected Magic-referenced COLLAB cases without expected/, their expected/
    copied into golden-expected/ and the sha256 of every captured file (provenance.json aside) written to the
    step summary, so the three runs of gate G1-MAGIC can be compared."""
    selected = [line.strip() for line in cases_file.read_text(encoding="utf-8").splitlines()
                if f"/{AREA}/cases/" in line and to_capture(REPO / line.strip())]
    if not selected:
        print(f"no {AREA} case without expected/ selected")
        return 0
    epoch = subprocess.run(["git", "log", "-1", "--format=%ct"], cwd=REPO, capture_output=True, text=True).stdout
    env = {**os.environ, "SOURCE_DATE_EPOCH": epoch.strip()}
    proc = subprocess.run([sys.executable, str(REPO / "tools/golden/capture.py"), "--runner", "container",
                           "--image", image, "--only-missing", *selected], cwd=REPO, env=env, check=False)
    digests = collect_expected(selected)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as out:
            out.write(f"### {AREA} captures (sha256)\n\n```\n" + "\n".join(digests) + "\n```\n")
    print("\n".join(digests))
    return proc.returncode


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--check", action="store_true", help="fail when the committed files differ from a fresh write")
    action.add_argument("--not-authored", action="store_true", help="list the CASES.md rows not written, with why")
    action.add_argument("--dispatch", action="store_true", help="print the golden-capture.yml dispatch command")
    action.add_argument("--generate", nargs=2, metavar=("CASE", "DIR"), help="write a generated input (COLLAB-DIFF-10)")
    action.add_argument("--ci-capture", type=Path, metavar="CASES_TXT", help="golden-capture.yml: capture COLLAB")
    parser.add_argument("--image", default="hefesto-golden:ci")
    args = parser.parse_args(argv)
    if args.check:
        problems = check()
        print("\n".join(problems) or f"{len(all_files())} {AREA} cases: no difference")
        return 1 if problems else 0
    if args.not_authored:
        print("\n".join(f"{row}: {why}" for row, why in NOT_AUTHORED.items()))
        return 0
    if args.dispatch:
        print(dispatch_command())
        return 0
    if args.generate:
        if args.generate[0] != "COLLAB-DIFF-10":
            parser.error("only COLLAB-DIFF-10 has a generated input")
        print(write_diff10(Path(args.generate[1])))
        return 0
    if args.ci_capture:
        return ci_capture(args.ci_capture, args.image)
    for path in write_all():
        print(path.relative_to(REPO))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

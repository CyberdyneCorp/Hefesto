# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the seal ring golden cases TAPEOUT-SEAL-01..18 (openspec/changes/m13-tapeout-sealring task 2.2,
design D14) and their rows of ``tests/golden/TAPEOUT/CASES.md``.

Each case is ``tests/golden/TAPEOUT/cases/TAPEOUT-SEAL-NN/`` with ``case.toml`` and ``input/``. The references
run only in the capture image (golden-capture.yml), unmodified, with ``PDK_ROOT`` pointing at the pinned trees
the cases stage as ``[[external]]`` inputs under ``input/pdk`` (docs/contributing/sealring-references.md):

* sky130: open_pdks ``sky130_gen_sealring.py`` (c6df28c1; the ``sky130`` data set, ciel 5740c4a8, holds it
  byte for byte under ``sky130A/libs.tech/magic/seal_ring_generator``), which runs Magic itself;
* IHP: ``sealring_side.tcl``, ``sealring_corner.tcl`` and ``generate_seal.py`` of IHP-Open-PDK 5e6d592e (the
  ``ihp`` set); the KLayout ``sealring`` PCell through LibreLane's ``tech/scripts/sealring.py`` (``ihp-sealring``);
* gf180mcu: the KLayout ``sealring.py`` LibreLane KLayout.SealRing runs (``gf180mcu-sealring``, Q-TAPEOUT-37).

The Python wrappers and Magic run through ``input/reference.sh`` (``sh``, in ``/work``); KLayout 0.30.0 runs in
batch mode (``klayout -b``) through the small drivers this script writes (``input/*.py``), which call the
reference scripts unchanged. ``[hefesto]`` runs ``input/hefesto.tcl`` through ``hefesto-cli --magic`` with the
PDK's rc file: the ``sealring`` command (requires_commands, so replay skips a case until it exists), then the
same Magic Tcl the reference ran where there is one (``post.tcl``, ``drc.tcl``, ``chip.tcl``). TAPEOUT-SEAL-06
needs no new command: Hefesto sources the PDK's cell scripts as Magic does.

GDS outputs are compared with ``stream-geometry`` and ``stream-hierarchy`` under the ``gds-dates`` mask
(BGNLIB/BGNSTR dates ignored, as the "iPad generation" scenario allows); ``.mag`` outputs with ``mag-backup``
under ``mag-timestamp``; the DRC consoles with ``drc-console``; ring continuity with ``ring-closed``.

The KLayout cases (TAPEOUT-SEAL-07, -08, -14, -16, -18) stage the ``gf180mcu-sealring`` and ``ihp-sealring``
sets (``goldenlib/external.py`` ``PDK_SETS``, round 2). The gf180mcu driver installs a minimal ``click`` stand-in
when the image's KLayout Python has none (the pinned ``sealring.py`` parses its four options with click); the
script itself runs unchanged. TAPEOUT-SEAL-09 is a hand-derived oracle: this script writes its ``expected/``.

Run ``python3 tools/golden/authoring/tapeout_seal_cases.py`` to (re)write the cases and the inventory rows;
``--check`` only lists the files that differ. Captured ``expected/`` directories are never touched.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from gdsgen import library, rect, sref, structure  # noqa: E402
from goldenlib.external import PDK_SETS  # noqa: E402

REPO = Path(__file__).resolve().parents[3]
GOLDEN = REPO / "tests" / "golden"
CASES = GOLDEN / "TAPEOUT" / "cases"
INVENTORY = GOLDEN / "TAPEOUT" / "CASES.md"
HEADER = "# SPDX-License-Identifier: Apache-2.0\n# Copyright 2026 The Hefesto Authors\n"
CAPABILITY = "tapeout-seal-ring"
DRIVER = "tools/golden/authoring/tapeout_seal_cases.py"

# Requirement headings of openspec/specs/tapeout-seal-ring/spec.md.
R_DIMS = "sky130 seal ring dimensions"
R_ASSEMBLY = "sky130 seal ring assembly"
R_PLACEMENT = "sky130 seal ring placement"
R_IHP_CELLS = "IHP seal ring cells"
R_IHP_ASSEMBLY = "IHP seal ring assembly"
R_GF = "Native gf180mcu seal ring"
R_VALIDATION = "Seal ring input validation"
R_HOST = "Reference generator host mechanics"
R_WRAP = "Wrap chip for every recipe"
R_COMMAND = "Seal ring command"
R_DRC = "Seal ring DRC cleanliness"

# Paths in the work directory (/work in the image).
PDK = "input/pdk"
SKY_MAGIC = f"{PDK}/sky130A/libs.tech/magic"
SKY_GEN = f"{SKY_MAGIC}/seal_ring_generator/sky130_gen_sealring.py"
SKY_RC = f"{SKY_MAGIC}/sky130A.magicrc"
IHP_MAGIC = f"{PDK}/ihp-sg13g2/libs.tech/magic"
IHP_RC = f"{IHP_MAGIC}/ihp-sg13g2.magicrc"
IHP_KL = f"{PDK}/ihp-sg13g2/libs.tech/klayout"
# The pinned sg13g2.lyp in the capture image (pins.toml [pdk_scripts.ihp_sealring_lyp], round 3).
IHP_LYP = "/opt/ref/share/pdk_scripts/ihp_sealring_lyp/ihp-sg13g2/libs.tech/klayout/tech/sg13g2.lyp"
# The sky130 KLayout deck in the capture image (pins.toml [pdk_scripts.sealring_sky130_deck], round 3).
SKY_DECK = "/opt/ref/share/pdk_scripts/sealring_sky130_deck/checks/tech-files/sky130A_mr.drc"
GF_MAGIC = f"{PDK}/gf180mcuD/libs.tech/magic"
GF_RC = f"{GF_MAGIC}/gf180mcuD.magicrc"
GF_KL = f"{PDK}/gf180mcuD/libs.tech/klayout"
GF_SCRIPT = f"{GF_KL}/tech/scripts/sealring.py"

SKY_EXTERNAL = {"source": "pdk", "path": "sky130A/libs.tech/magic", "to": "pdk/sky130A/libs.tech/magic"}
IHP_EXTERNAL = {"source": "pdk", "set": "ihp", "path": "ihp-sg13g2/libs.tech/magic",
                "to": "pdk/ihp-sg13g2/libs.tech/magic"}
GF_EXTERNAL = {"source": "pdk", "set": "gf180mcu", "path": "gf180mcuD/libs.tech/magic",
               "to": "pdk/gf180mcuD/libs.tech/magic"}


def _kl(pdk_set: str, variant: str, sub: str) -> dict:
    """One directory of a seal ring set's subset (scripts/fetch_pdk.py DATA_SETS), staged at its PDK path."""
    path = f"{variant}/libs.tech/klayout/{sub}"
    return {"source": "pdk", "set": pdk_set, "path": path, "to": f"pdk/{path}"}


# The KLayout trees a case stages: the IHP PCell library, its autorun macros and LibreLane's sealring.py; the
# gf180mcu sealring.py and its PCell library. The decks (tech/drc) only for TAPEOUT-SEAL-14.
IHP_KL_EXTERNAL = (_kl("ihp-sealring", "ihp-sg13g2", "python"), _kl("ihp-sealring", "ihp-sg13g2", "tech/pymacros"),
                   _kl("ihp-sealring", "ihp-sg13g2", "tech/scripts"))
GF_KL_EXTERNAL = (_kl("gf180mcu-sealring", "gf180mcuD", "tech/scripts"),
                  _kl("gf180mcu-sealring", "gf180mcuD", "tech/pymacros/sealring_cells"))
KL_DECK_EXTERNAL = (_kl("ihp-sealring", "ihp-sg13g2", "tech/drc"), _kl("gf180mcu-sealring", "gf180mcuD", "tech/drc"))

SKY_ENV = {"PDK_ROOT": "{work}/input/pdk", "PDK": "sky130A"}
IHP_ENV = {"PDK_ROOT": "{work}/input/pdk", "PDK": "ihp-sg13g2", "MAGTYPE": "mag"}
GF_ENV = {"PDK_ROOT": "{work}/input/pdk", "PDK": "gf180mcuD"}
# sg13g2_pycell_lib reads its UTF-8 JSON tech files with the locale's encoding, which is ASCII in the capture
# image: KLayout's Python runs in UTF-8 mode for SEAL-07.
KL_UTF8_ENV = {"PYTHONUTF8": "1", "LC_ALL": "C.UTF-8"}

GDS_MASKS = ("gds-dates",)
# Q-TAPEOUT-300: the gf180mcu references (4 to 40 MB) are kept as their stream-geometry digest (round 3).
DIGEST = "stream-geometry-digest"
MAG_MASKS = ("mag-timestamp",)
# The DRC cases run different scripts (Magic input/commands.tcl, hefesto-cli input/hefesto.tcl), and both
# print `Loading "<script>" from command line.` after the technology's messages, where the magic-console
# preamble rule no longer strips it: the mask names neither script.
SCRIPT_LINE_MASK = 'regex:Loading "input/(?:commands|hefesto)\\.tcl" from command line\\.'
CONSOLE_MASKS = ("magic-stamp-note", "magic-tech-sections", SCRIPT_LINE_MASK)
# Q-TAPEOUT-303: TAPEOUT-SEAL-18's Magic reads the reference ring with `gds read` and prints the read's lines
# (the Calma undo warning, the library lines, one `Reading` line per structure) right after the masked script
# line; Hefesto generates its ring and prints none. The mask matches that block, or nothing, at the same place
# in both outputs, so only those lines are absorbed and the DRC lines stay compared (no stdout deviation).
GDS_READ_MASK = (r"regex:(?<=<masked>\n)(?:Warning: Calma reading is not undoable!  I hope that's OK\.\n"
                 r'(?:Library [^\n]*\n)*(?:Reading "[^"\n]*"\.\n)*)?')

KL_SETS_STAGED = {"gf180mcu-sealring", "ihp-sealring"} <= set(PDK_SETS)
BLOCKED_SETS = ("goldenlib/external.py PDK_SETS does not list the gf180mcu-sealring and ihp-sealring data sets "
                "yet, so the KLayout trees cannot be staged (m13-tapeout-sealring task 2.5, round 2)")


@dataclass(frozen=True)
class Output:
    name: str
    source: str
    comparator: str
    masks: tuple[str, ...] = ()
    display: str | None = None


@dataclass
class SealCase:
    number: int
    requirements: list[str]
    description: str
    reference_argv: list[str]
    hefesto_args: list[str]
    outputs: list[Output]
    files: dict[str, str | bytes] = field(default_factory=dict)
    external: list[dict] = field(default_factory=list)
    env: dict[str, str] = field(default_factory=dict)
    notes: list[str] = field(default_factory=list)
    capture_blocked: list[str] = field(default_factory=list)
    hand_derived: str = ""
    expected: dict[str, bytes] = field(default_factory=dict)
    requires: list[str] = field(default_factory=lambda: ["sealring"])
    timeout_s: int = 0
    inventory: tuple[str, str, str] = ("", "", "")  # CASES.md: input description, what to capture, covered

    @property
    def id(self) -> str:
        return f"TAPEOUT-SEAL-{self.number:02d}"


# --- shared pieces ------------------------------------------------------------------------------------------

def magic_args(rc: str, script: str = "input/hefesto.tcl", trust: str = "") -> list[str]:
    """hefesto-cli in Magic mode with a PDK rc file (``--trust-pdk`` lets the rc file's scripts run)."""
    return ["--no-log", "--diagnostics=magic", "--trust-pdk", trust, "--magic", "-dnull", "-noconsole",
            "-rcfile", rc, script]


SKY_HEFESTO = magic_args(SKY_RC, trust="sky130A")
IHP_HEFESTO = magic_args(IHP_RC, trust="ihp-sg13g2")
GF_HEFESTO = magic_args(GF_RC, trust="gf180mcuD")
SH = ["sh", "input/reference.sh"]


def gds_outputs(source: str, name: str | None = None) -> list[Output]:
    """A GDS output compared as flat geometry and as hierarchy, dates ignored."""
    base = name or source.replace("/", "__")
    stem = base[:-4] if base.endswith(".gds") else base
    return [Output(base, source, "stream-geometry", GDS_MASKS),
            Output(f"{stem}.hier.gds", source, "stream-hierarchy", GDS_MASKS)]


def mag_output(source: str) -> Output:
    return Output(source.replace("/", "__"), source, "mag-backup", MAG_MASKS)


def sky_ring_outputs(directory: str) -> list[Output]:
    return [*gds_outputs(f"{directory}/advSeal_6um_gen.gds"), mag_output(f"{directory}/advSeal_6um_gen.mag"),
            mag_output(f"{directory}/seal_ring_corner_abstract.mag")]


def console_outputs(masks: tuple[str, ...] = CONSOLE_MASKS) -> list[Output]:
    return [Output("stdout.txt", "stdout", "drc-console", masks),
            Output("stderr.txt", "stderr", "drc-console", masks)]


def shell(case_id: str, purpose: str, body: list[str]) -> str:
    return "\n".join(["#!/bin/sh", f"# {case_id}: {purpose}",
                      f"# Reference run (capture image only). Generated by {DRIVER}.", "set -e", *body]) + "\n"


def tcl(case_id: str, purpose: str, body: list[str]) -> str:
    return "\n".join([f"# {case_id}: {purpose}", f"# Generated by {DRIVER}.", *body]) + "\n"


PROBE = ["proc probe {script} {", "    set code [catch {uplevel #0 $script} result]",
         "    puts [list $code $result]", "    flush stdout", "}"]


def sky_generate(width: str, height: str, directory: str, *options: str, log: str = "") -> str:
    """One run of the unmodified sky130 generator (Magic inside), its own messages to ``log``."""
    line = " ".join(["python3", SKY_GEN, width, height, directory, *options])
    return f"{line} > {log or directory + '.log'}"


def ihp_generate(*arguments: str, up: str = "") -> str:
    return f"python3 {up}{IHP_MAGIC}/generate_seal.py {' '.join(arguments)} > generate_seal.log"


def ihp_magic(script: str, up: str = "", log: str = "post.log") -> str:
    return f"magic -dnull -noconsole -rcfile {up}{IHP_RC} {up}{script} > {log}"


# post.tcl: the IHP ring's extent (internal units) and its GDS, from the cells generate_seal.py wrote. Run by
# Magic after the script and by Hefesto after `sealring generate`.
IHP_POST = ["drc off", "crashbackups stop", "units internal", "load sealring_complete", "select top cell",
            "set f [open extent.txt w]", "puts $f [box values]", "close $f", "gds write sealring_complete",
            "quit -noprompt"]


def chip_tcl(case_id: str, width: str, height: str) -> str:
    """The test chip `chip`: metal1 squares at two corners (its extent 0 0 width height) and, in the
    middle, two metal1 squares 0.1 um apart, a spacing violation in every PDK (sky130 m1.2 0.14 um,
    IHP M1.b 0.18 um, gf180mcu M1.2a 0.23 um)."""
    w, h = float(width), float(height)
    mx, my = w / 2, h / 2
    return tcl(case_id, f"the test chip `chip` ({width} x {height} um)", [
        "load chip", "box 0um 0um 1um 1um", "paint metal1",
        f"box {w - 1:g}um {h - 1:g}um {width}um {height}um", "paint metal1",
        f"box {mx - 10:g}um {my - 5:g}um {mx:g}um {my + 5:g}um", "paint metal1",
        f"box {mx + 0.1:g}um {my - 5:g}um {mx + 10:g}um {my + 5:g}um", "paint metal1"])


def drc_tcl(case_id: str, offset: str) -> str:
    """The sealed test chip and its DRC (design D12): `chip_sealed` with the ring cell ($ring_cell, set by
    the caller) at the origin and `chip` at (offset, offset); drc check, drc listall why, drc count total."""
    return tcl(case_id, "assemble the sealed test chip and run Magic's DRC on it", [
        *PROBE, "addpath .", "if {[catch {", "source input/chip.tcl", "load chip_sealed",
        "box 0um 0um 0um 0um", "probe {getcell $::ring_cell}",
        f"box {offset}um {offset}um {offset}um {offset}um", "probe {getcell chip}",
        "probe {select top cell}", "probe {box grow center 100}", "probe {drc check}", "probe {drc catchup}",
        "probe {drc listall why}", "probe {drc count total}", "} scriptError]} {",
        "    puts [list script-error $scriptError]", "    flush stdout", "}", "quit -noprompt"])


def blocked(*reasons: str) -> list[str]:
    """The capture_blocked reasons that still hold (the data-set one goes once PDK_SETS lists the sets)."""
    return [r for r in reasons if not (r == BLOCKED_SETS and KL_SETS_STAGED)]


def kl_externals(*groups: tuple[dict, ...]) -> list[dict]:
    return [ext for group in groups for ext in group] if KL_SETS_STAGED else []


# --- KLayout drivers (run as `klayout -b -r input/<driver>.py -rd name=value ...`) --------------------------

IHP_PCELL_PY = '''\
# KLayout driver (TAPEOUT-SEAL-07): IHP's sealring PCell through LibreLane's KLAYOUT_SEALRING_SCRIPT for
# ihp-sg13g2 (libs.tech/klayout/tech/scripts/sealring.py), run unchanged. Batch mode runs no autorun macros, so
# this first does what tech/pymacros/autorun.lym does: put libs.tech/klayout/python and pycell4klayout-api on
# sys.path and import sg13g2_pycell_lib, which registers the SG13_dev library for technology sg13g2.
#   klayout -b -r input/ihp_pcell.py -rd klayout=<libs.tech/klayout> -rd lyp=<sg13g2.lyp> -rd length=<X um> \\
#           -rd width=<Y um> -rd output=<gds>
# Generated by tools/golden/authoring/tapeout_seal_cases.py.
# The pinned pycell4klayout-api (cni/dlo.py) imports tkinter and runs the PCell parameter callbacks through
# tkinter.Tcl(), so KLayout's Python needs tkinter (python3-tk in the capture image).
# sg13g2_pycell_lib (sg13_tech.py) reads its layer table from tech/sg13g2.lyp or from $KLAYOUT_LYP_FILE: the
# ihp-sealring data set does not hold that file, so `lyp` names the pinned copy (pins.toml
# [pdk_scripts.ihp_sealring_lyp]). Without it every Layer() of the PCell raises inside PCellWrapper.produce,
# which only prints the traceback, and the cell comes out empty (capture run 47678656056). The driver stops
# with an error in that case instead of writing an empty ring.
import os
import runpy
import sys

import pya

ROOT = os.path.abspath(klayout)  # noqa: F821 (-rd)
LYP = os.path.abspath(lyp)  # noqa: F821 (-rd)
if not os.path.isfile(LYP):
    raise RuntimeError(f"ihp_pcell.py: layer properties {LYP} not found")
os.environ["KLAYOUT_LYP_FILE"] = LYP
for sub in ("python", os.path.join("python", "pycell4klayout-api", "source", "python")):
    path = os.path.join(ROOT, sub)
    if path not in sys.path:
        sys.path.append(path)
import sg13g2_pycell_lib  # noqa: E402,F401
from cni.tech import Tech  # noqa: E402

if not Tech.get("SG13_dev").stream_layers():
    raise RuntimeError(f"ihp_pcell.py: SG13_dev has no layers (read from {LYP})")

runpy.run_path(os.path.join(ROOT, "tech", "scripts", "sealring.py"), run_name="__main__",
               init_globals={"length": length, "width": width, "output": output})  # noqa: F821 (-rd)

written = pya.Layout()
written.read(output)  # noqa: F821 (-rd)
if all(cell.bbox().empty() for cell in written.each_cell()):
    raise RuntimeError(f"ihp_pcell.py: the sealring PCell wrote no shape to {output}")  # noqa: F821 (-rd)
'''

GF_SEALRING_PY = '''\
# KLayout driver (TAPEOUT-SEAL-08, -14, -16, -18): the gf180mcu seal ring script LibreLane KLayout.SealRing runs
# (librelane/steps/klayout.py run_generic), unchanged, with LibreLane's arguments (--die-width and --die-height
# formatted with "%f"); PDK_ROOT and PDK come from the case's environment, as LibreLane sets them.
#   klayout -b -r input/gf180_sealring.py -rd script=<sealring.py> -rd input_gds=<gds> -rd output=<gds> \\
#           -rd w=<um> -rd h=<um>
# Generated by tools/golden/authoring/tapeout_seal_cases.py.
# The script's command line goes through click. When KLayout's Python has no click, a minimal stand-in is
# installed first: @click.command() runs the function with the --name value options of sys.argv, converted
# by each @click.option's `type`, which is all sealring.py uses (four options, no defaults or prompts).
import runpy
import sys
import types

try:
    import click  # noqa: F401
except ImportError:
    def _option(name, type=str, **_):  # noqa: A002 (click's keyword)
        def mark(function):
            function.__dict__.setdefault("_options", {})[name.lstrip("-").replace("-", "_")] = (name, type)
            return function
        return mark

    def _command(*_, **__):
        def wrap(function):
            def run():
                given = dict(zip(sys.argv[1::2], sys.argv[2::2]))
                kwargs = {key: (kind(given[name]) if name in given else None)
                          for key, (name, kind) in function.__dict__.get("_options", {}).items()}
                function(**kwargs)
                sys.exit(0)
            return run
        return wrap

    sys.modules["click"] = types.SimpleNamespace(command=_command, option=_option)

sys.argv = [script, "--input", input_gds, "--output", output,  # noqa: F821 (-rd)
            "--die-width", "%f" % float(w), "--die-height", "%f" % float(h)]  # noqa: F821 (-rd)
try:
    runpy.run_path(script, run_name="__main__")  # noqa: F821 (-rd)
except SystemExit as stop:  # click ends its command with sys.exit(0)
    if stop.code not in (None, 0):
        raise
'''

XOR_LAYERS_PY = '''\
# KLayout driver (TAPEOUT-SEAL-07, Q-TAPEOUT-13): the per-layer XOR of two streams, written as text.
#   klayout -b -r input/xor_layers.py -rd a=<gds> -rd b=<gds> -rd out=<txt> [-rd align=<L/D>]
# Every top cell of each stream is flattened and merged per layer/datatype at the finer of the two database
# units. With `align`, stream a is moved so that the lower-left corner of its bounding box on that layer lands
# on b's; when either stream has nothing on that layer, an "align L/D missing in a|b" line is written and the
# streams are compared unaligned. Each line: "L/D <area of a> <area of b> <area of a XOR b> <polygons of a XOR b>", areas in um^2
# ("%.6f"). Generated by tools/golden/authoring/tapeout_seal_cases.py.
import pya


def regions(path, dbu):
    layout = pya.Layout()
    layout.read(path)
    scale = pya.ICplxTrans(layout.dbu / dbu)
    result = {}
    for index in layout.layer_indexes():
        info = layout.get_info(index)
        region = pya.Region()
        for top in layout.top_cells():
            region.insert(top.begin_shapes_rec(index))
        result[(info.layer, info.datatype)] = region.transformed(scale).merged()
    return layout.dbu, result


def finest(*paths):
    dbus = []
    for path in paths:
        layout = pya.Layout()
        layout.read(path)
        dbus.append(layout.dbu)
    return min(dbus)


DBU = finest(a, b)  # noqa: F821 (-rd)
_, RA = regions(a, DBU)  # noqa: F821 (-rd)
_, RB = regions(b, DBU)  # noqa: F821 (-rd)
LINES = ["dbu %g" % DBU]
ALIGN = globals().get("align")
KEY = tuple(int(v) for v in ALIGN.split("/")) if ALIGN else None
if KEY and (RA.get(KEY, pya.Region()).is_empty() or RB.get(KEY, pya.Region()).is_empty()):
    # Nothing to align on: say which stream lacks the layer and compare the streams unaligned.
    LINES.append("align %s missing in%s%s" % (ALIGN, " a" if RA.get(KEY, pya.Region()).is_empty() else "",
                                            " b" if RB.get(KEY, pya.Region()).is_empty() else ""))
    KEY = None
if KEY:
    key = KEY
    shift = RB[key].bbox().p1 - RA[key].bbox().p1
    RA = {k: r.moved(shift) for k, r in RA.items()}
    LINES.append("align %s %.6f %.6f" % (ALIGN, shift.x * DBU, shift.y * DBU))
for key in sorted(set(RA) | set(RB)):
    ra, rb = RA.get(key, pya.Region()), RB.get(key, pya.Region())
    xor = ra ^ rb
    LINES.append("%d/%d %.6f %.6f %.6f %d" % (key[0], key[1], ra.area() * DBU * DBU, rb.area() * DBU * DBU,
                                             xor.area() * DBU * DBU, xor.count()))
with open(out, "w") as handle:  # noqa: F821 (-rd)
    handle.write("\\n".join(LINES) + "\\n")
'''

EXTENT_PY = '''\
# KLayout driver (TAPEOUT-SEAL-16): the name and extent (um, "%.3f") of every top cell of a stream.
#   klayout -b -r input/extent.py -rd gds=<gds> -rd out=<txt>
# Generated by tools/golden/authoring/tapeout_seal_cases.py.
import pya

layout = pya.Layout()
layout.read(gds)  # noqa: F821 (-rd)
with open(out, "w") as handle:  # noqa: F821 (-rd)
    for top in sorted(layout.top_cells(), key=lambda c: c.name):
        box = top.dbbox()
        handle.write("%s %.3f %.3f %.3f %.3f\\n" % (top.name, box.left, box.bottom, box.right, box.top))
'''

LYRDB_RULES_PY = '''\
# TAPEOUT-SEAL-14: the rule names a KLayout report database (.lyrdb) reports, with their item counts, one
# "<rule> <count>" line per rule in name order (python3 lyrdb_rules.py <file.lyrdb>).
# Generated by tools/golden/authoring/tapeout_seal_cases.py.
import collections
import sys
import xml.etree.ElementTree as ET

counts = collections.Counter(item.findtext("category", "").strip("'")
                             for item in ET.parse(sys.argv[1]).getroot().iter("item"))
for rule in sorted(counts):
    print(rule, counts[rule])
'''


def empty_top_gds(name: str) -> bytes:
    """A stream with one empty cell, the input layout the gf180mcu script inserts its ring into."""
    return library("lib", [structure(name, [])])


def proj_gds() -> bytes:
    """TAPEOUT-SEAL-16's input: `proj_sealed` placing `proj` at (26 um, 26 um); `proj` holds metal1 (34/0)
    squares at its corners (extent 0 0 3880 5070 um) and a 100 um square at (100, 100) um."""
    proj = [rect(34, 0, 0, 0, 1000, 1000), rect(34, 0, 3879000, 5069000, 3880000, 5070000),
            rect(34, 0, 100000, 100000, 200000, 200000)]
    return library("lib", [structure("proj_sealed", [sref("proj", (26000, 26000))]), structure("proj", proj)])


# --- sky130 (Magic through sky130_gen_sealring.py) ---------------------------------------------------------

def sky_generation_case(number: int, args: list[str], hefesto: str, *, requirements: list[str], description: str,
                        notes: list[str], inventory: tuple[str, str, str], variant_gen: str = "") -> SealCase:
    """A case that runs the generator once into out/ and compares its three files."""
    case_id = f"TAPEOUT-SEAL-{number:02d}"
    gen = variant_gen or SKY_GEN
    body = [" ".join(["python3", gen, *args[:2], "out", *args[2:]]) + " > generate.log"]
    hef = ["set ::recipes [sealring recipes]", hefesto, "quit -noprompt"]
    return SealCase(number, requirements, description, SH, SKY_HEFESTO, sky_ring_outputs("out"),
                    files={"reference.sh": shell(case_id, description, body),
                           "hefesto.tcl": tcl(case_id, description, hef)},
                    external=[SKY_EXTERNAL], env=dict(SKY_ENV), notes=notes, inventory=inventory)


def seal_01() -> SealCase:
    return sky_generation_case(
        1, ["1000", "1000"], "sealring generate sky130A 1000 1000 -dir out",
        requirements=[R_DIMS, R_ASSEMBLY, R_HOST, R_COMMAND],
        description="sky130A: sky130_gen_sealring.py 1000 1000 out (W = H = 1000: fwidth 1012, swidth 101200, "
                    "dwidth 202400, qwidth 50600, nslotsX 38)",
        notes=["Hefesto: `sealring generate sky130A 1000 1000 -dir out` (spec scenario \"Generate from a script\")."],
        inventory=("S: `sky130_gen_sealring.py 1000 1000 out`; Hefesto `sealring generate sky130A 1000 1000 -dir out`",
                   "`advSeal_6um_gen.gds` (geometry, hierarchy), `advSeal_6um_gen.mag`, "
                   "`seal_ring_corner_abstract.mag`",
                   f"{R_DIMS}; {R_ASSEMBLY}; {R_HOST}; {R_COMMAND}"))


def seal_02() -> SealCase:
    return sky_generation_case(
        2, ["2932", "3532", "-outer"], "sealring generate sky130A 2932 3532 -outer -dir out",
        requirements=[R_DIMS, R_COMMAND],
        description="sky130A: sky130_gen_sealring.py 2932 3532 out -outer (the computation uses W = 2920, "
                    "H = 3520)",
        notes=[],
        inventory=("S: `sky130_gen_sealring.py 2932 3532 out -outer`", "as TAPEOUT-SEAL-01",
                   f"{R_DIMS}; {R_COMMAND}"))


def seal_03() -> SealCase:
    case_id = "TAPEOUT-SEAL-03"
    description = ("sky130A off-grid sizes kept as given (Hefesto -exact, Q-TAPEOUT-12): 1000.0049 x 1000 "
                   "(dwidth = 2 swidth) and 1000.0075 x 1000 (swidth 101201 rounds half-even up, dwidth "
                   "202401 truncates: dwidth = 2 swidth - 1, the 5 nm quadrant misalignment)")
    body = [sky_generate("1000.0049", "1000", "out"), sky_generate("1000.0075", "1000", "out_mismatch")]
    hef = ["set ::recipes [sealring recipes]", "sealring generate sky130A 1000.0049 1000 -exact -dir out",
           "sealring generate sky130A 1000.0075 1000 -exact -dir out_mismatch", "quit -noprompt"]
    return SealCase(3, [R_DIMS, R_VALIDATION], description, SH, SKY_HEFESTO,
                    [*sky_ring_outputs("out"), *sky_ring_outputs("out_mismatch")],
                    files={"reference.sh": shell(case_id, description, body),
                           "hefesto.tcl": tcl(case_id, description, hef)},
                    external=[SKY_EXTERNAL], env=dict(SKY_ENV),
                    notes=["Arithmetic (IEEE double, as Python): 1012.0049*100 = 101200.49 -> 101200, *200 = "
                           "202400.98 -> 202400 (equal); 1012.0075*100 = 101200.75 -> 101201, *200 = 202401.5 "
                           "-> 202401 = 2*101201 - 1. Design D14 names only 1000.0049, which does not reach the "
                           "mismatch; 1000.0075 is added for Q-TAPEOUT-12.",
                           "Hefesto also warns TAPEOUT-SEALRING-004 for the second size (Q-TAPEOUT-12). The "
                           "console is not an output of this case, so the warning is not compared here; the unit "
                           "test 'Option -exact keeps an off-grid size and warns' checks it. Task 2.6 adds a "
                           "messages output and its deviation entry."],
                    inventory=("S: `sky130_gen_sealring.py 1000.0049 1000 out` and `1000.0075 1000 out_mismatch`; "
                               "Hefesto with `-exact`",
                               "both rings as TAPEOUT-SEAL-01 (swidth/dwidth agree, then disagree by one unit); "
                               "the TAPEOUT-SEALRING-004 warning is not compared yet (unit-tested; task 2.6)",
                               f"{R_DIMS}; {R_VALIDATION} (Q-TAPEOUT-12)"))


def seal_04() -> SealCase:
    case_id = "TAPEOUT-SEAL-04"
    description = ("sky130A no-overwrite: 1000 x 1000 into out/, then 1200 x 1200 into out/ without -force "
                   "(files unchanged, one error per file), then with -force (files replaced)")
    body = [sky_generate("1000", "1000", "out", log="first.log"),
            sky_generate("1200", "1200", "out", log="noforce.log"),
            "mkdir -p after_noforce && cp out/* after_noforce/",
            sky_generate("1200", "1200", "out", "-force", log="force.log"),
            "mkdir -p after_force && cp out/* after_force/",
            "grep '^ERROR' noforce.log > messages_noforce.txt || true",
            "grep '^ERROR' force.log > messages_force.txt || true"]
    hef = ["set ::recipes [sealring recipes]", "sealring generate sky130A 1000 1000 -dir out",
           "proc attempt {name args} {", "    set code [catch {sealring generate {*}$args} message]",
           "    set f [open messages_$name.txt w]", "    if {$code} {puts $f $message}", "    close $f",
           "    file mkdir after_$name", "    foreach p [glob out/*] {file copy -force $p after_$name/}", "}",
           "attempt noforce sky130A 1200 1200 -dir out", "attempt force sky130A 1200 1200 -dir out -force",
           "quit -noprompt"]
    outputs = [*sky_ring_outputs("after_noforce"), *sky_ring_outputs("after_force"),
               Output("messages_noforce.txt", "messages_noforce.txt", "bytes"),
               Output("messages_force.txt", "messages_force.txt", "bytes")]
    return SealCase(4, [R_ASSEMBLY, R_COMMAND], description, SH, SKY_HEFESTO, outputs,
                    files={"reference.sh": shell(case_id, description, body),
                           "hefesto.tcl": tcl(case_id, description, hef)},
                    external=[SKY_EXTERNAL], env=dict(SKY_ENV),
                    notes=["after_noforce/ must hold the 1000 x 1000 ring (left unchanged), after_force/ the "
                           "1200 x 1200 one. GDS dates are masked, so the files are compared by content.",
                           "Documented deviation (Q-TAPEOUT-39, task 2.6): the reference prints one ERROR line "
                           "per existing file and installs nothing; Hefesto fails once with "
                           "TAPEOUT-SEALRING-020 naming the first file (messages_noforce.txt differs)."],
                    inventory=("S: rerun into a folder with outputs (1000, then 1200 without and with `-force`)",
                               "the files after each run (unchanged, then replaced); messages (deviation: "
                               "Hefesto's coded text)", f"{R_ASSEMBLY}; {R_COMMAND} (Q-TAPEOUT-39)"))


def seal_05() -> SealCase:
    case_id = "TAPEOUT-SEAL-05"
    description = ("sky130A wrap: the ring for a 1000 x 1000 um chip (sky130_gen_sealring.py 1000 1000 .) "
                   "placed by getcell in chip_sealed at (0, 0) and chip at (6 um, 6 um), writeall")
    body = [sky_generate("1000", "1000", ".", log="generate.log"),
            f"magic -dnull -noconsole -rcfile {SKY_RC} input/commands.tcl > magic.log"]
    extent = ["load chip_sealed", "select top cell", "units microns", "set f [open extent.txt w]",
              "puts $f [box values]", "close $f"]
    reference = ["drc off", "source input/chip.tcl", "load chip_sealed", "box 0um 0um 0um 0um",
                 "getcell advSeal_6um_gen", "box 6um 6um 6um 6um", "getcell chip", "writeall force", *extent,
                 "quit -noprompt"]
    hef = ["drc off", "source input/chip.tcl", "set ::sealed [sealring wrap sky130A]", "writeall force", *extent,
           "quit -noprompt"]
    outputs = [mag_output("chip_sealed.mag"), mag_output("chip.mag"), Output("extent.txt", "extent.txt", "bytes")]
    return SealCase(5, [R_PLACEMENT, R_WRAP], description, SH, SKY_HEFESTO, outputs,
                    files={"reference.sh": shell(case_id, description, body),
                           "commands.tcl": tcl(case_id, "the reference placement (Magic)", reference),
                           "hefesto.tcl": tcl(case_id, "sealring wrap", hef),
                           "chip.tcl": chip_tcl(case_id, "1000", "1000")},
                    external=[SKY_EXTERNAL], env=dict(SKY_ENV),
                    notes=["Spec scenario \"Wrap chip\": chip_sealed holds advSeal_6um_gen at (0, 0) and chip at "
                           "(6 um, 6 um); extent 1012 x 1012 um. Hefesto's instance names may differ from "
                           "getcell's (advSeal_6um_gen_0, chip_0): a difference is recorded as a deviation."],
                    inventory=("S: chip 1000 x 1000 um; reference: generator + `getcell` at (0, 0) and (6, 6) um; "
                               "Hefesto `sealring wrap sky130A`", "`chip_sealed.mag`, `chip.mag`, extent",
                               f"{R_PLACEMENT}; {R_WRAP}"))


# --- IHP (Magic cell scripts and generate_seal.py) ---------------------------------------------------------

def seal_06() -> SealCase:
    case_id = "TAPEOUT-SEAL-06"
    description = ("ihp-sg13g2 cells: sealring_side.tcl (default length 21600), again with sealring_width "
                   "50000 and sealring_suffix _long, and sealring_corner.tcl, sourced in Magic; writeall")
    script = ["drc off", "crashbackups stop", "set magic_dir $::env(PDK_ROOT)/ihp-sg13g2/libs.tech/magic",
              "source $magic_dir/sealring_side.tcl", "set sealring_width 50000", "set sealring_suffix _long",
              "source $magic_dir/sealring_side.tcl", "source $magic_dir/sealring_corner.tcl",
              "writeall force sealring_side", "writeall force sealring_side_long", "writeall force sealring_corner",
              "quit -noprompt"]
    outputs = [mag_output("sealring_side.mag"), mag_output("sealring_side_long.mag"),
               mag_output("sealring_corner.mag")]
    reference = ["magic", "-dnull", "-noconsole", "-rcfile", IHP_RC, "input/commands.tcl"]
    return SealCase(6, [R_IHP_CELLS], description, reference,
                    IHP_HEFESTO, outputs,
                    files={"commands.tcl": tcl(case_id, description, script),
                           "hefesto.tcl": tcl(case_id, "gated on the sealring command, then the reference script",
                                              ["set ::recipes [sealring recipes]", "source input/commands.tcl"])},
                    external=[IHP_EXTERNAL], env=dict(IHP_ENV),
                    notes=["hefesto-cli runs input/commands.tcl after `sealring recipes`: it sources the PDK's cell "
                           "scripts as Magic does (the Tcl fallback of Q-TAPEOUT-36), and the native cells must "
                           "save the same files (design D6). The gate keeps the case out of replay until the "
                           "sealring command lands with the IHP cells (task 6.1)."],
                    inventory=("I: source `sealring_side.tcl` (default and `sealring_width 50000`, suffix `_long`) "
                               "and `sealring_corner.tcl` in Magic", "`.mag` of each cell", R_IHP_CELLS))


def ihp_assembly_case(number: int, arguments: list[str], hefesto: str, *, description: str, notes: list[str],
                      outputs: list[Output], inventory: tuple[str, str, str]) -> SealCase:
    """generate_seal.py with ``arguments`` in /work, then Magic's post.tcl (extent.txt, sealring_complete.gds)."""
    case_id = f"TAPEOUT-SEAL-{number:02d}"
    body = [ihp_generate(*arguments), ihp_magic("input/post.tcl")]
    hef = ["set ::recipes [sealring recipes]", hefesto, "source input/post.tcl"]
    return SealCase(number, [R_IHP_ASSEMBLY], description, SH, IHP_HEFESTO, outputs,
                    files={"reference.sh": shell(case_id, description, body),
                           "post.tcl": tcl(case_id, "extent and GDS of sealring_complete", IHP_POST),
                           "hefesto.tcl": tcl(case_id, description, hef)},
                    external=[IHP_EXTERNAL], env=dict(IHP_ENV), notes=notes, inventory=inventory)


def ring_outputs() -> list[Output]:
    return [*gds_outputs("sealring_complete.gds"),
            Output("sealring_complete.ring.txt", "sealring_complete.gds", "ring-closed", GDS_MASKS),
            Output("extent.txt", "extent.txt", "bytes")]


def seal_10() -> SealCase:
    outputs = [mag_output("sealring_complete.mag"), mag_output("sealring_side.mag"),
               mag_output("sealring_corner.mag"), *ring_outputs()]
    return ihp_assembly_case(
        10, ["1000"], "sealring generate ihp-sg13g2 1000 -magic -dir .",
        description="ihp-sg13g2 square frame: generate_seal.py 1000 (Q-TAPEOUT-33: iheight = iwidth + separation)",
        notes=["Q-TAPEOUT-33 (verify): the ring-closed report of sealring_complete.gds shows whether the "
               "reference ring is open or not square (extent.txt: internal units). Expected from the script: the "
               "west and east sides end at y = iwidth - 1360 while the north corners start at iheight - 1360 = "
               "iwidth + separation - 1360, a gap of one separation (2160 units = 10.8 um). Task 2.6 records the "
               "outcome as Q-TAPEOUT-33's Verified line; if it is a fix, this case gets a documented deviation."],
        outputs=outputs,
        inventory=("I: `generate_seal.py 1000` (square)", "`sealring_complete.mag`, cells; GDS; ring continuity "
                   "(`ring-closed`) and extent", f"{R_IHP_ASSEMBLY} (Q-TAPEOUT-33, verify)"))


def seal_11() -> SealCase:
    outputs = [Output("cells.mag.txt", "derived:files:*.mag", "mag-backup", MAG_MASKS),
               mag_output("sealring_complete.mag")]
    return ihp_assembly_case(
        11, ["1000", "1000.0"], "sealring generate ihp-sg13g2 1000 1000.0 -magic -dir .",
        description="ihp-sg13g2 square frame typed two ways: generate_seal.py 1000 1000.0 (Q-TAPEOUT-34)",
        notes=["Q-TAPEOUT-34 (fix, both modes): the reference compares the argument strings, so `1000 1000.0` "
               "writes sealring_side_topbottom and sealring_side_leftright; Hefesto compares internal units and "
               "writes sealring_side. cells.mag.txt (every .mag written, by name) carries a documented deviation "
               "(task 2.6)."],
        outputs=outputs,
        inventory=("I: `generate_seal.py 1000 1000.0`", "cell names (every `.mag`; documented deviation)",
                   f"{R_IHP_ASSEMBLY} (Q-TAPEOUT-34)"))


def seal_12() -> SealCase:
    outputs = [mag_output("sealring_complete.mag"), mag_output("sealring_side_topbottom.mag"),
               mag_output("sealring_side_leftright.mag"), mag_output("sealring_corner.mag"), *ring_outputs()]
    return ihp_assembly_case(
        12, ["1000", "1500", "5"], "sealring generate ihp-sg13g2 1000 1500 -separation 5 -magic -dir .",
        description="ihp-sg13g2 frame 1000 x 1500 um with extra separation 5 um: generate_seal.py 1000 1500 5 "
                    "(separation u2i(10.8 + 2*5))",
        notes=["Spec scenario \"Non-square IHP frame\" (with E = 5): sealring_side_topbottom (length iwidth - "
               "7000) and sealring_side_leftright (iheight - 7000), sealring_corner_ne at (iwidth - 1360, "
               "iheight - 1360)."],
        outputs=outputs,
        inventory=("I: `generate_seal.py 1000 1500 5`", "every `.mag`; GDS; ring continuity and extent",
                   R_IHP_ASSEMBLY))


def seal_07() -> SealCase:
    case_id = "TAPEOUT-SEAL-07"
    description = ("ihp-sg13g2 Q-TAPEOUT-13: generate_seal.py's Magic assembly against the KLayout sealring "
                   "PCell for a 2 x 2 mm and a 1 x 3 mm die, XOR per layer")
    up = "../"

    def magic_run(directory: str, *arguments: str) -> list[str]:
        return [f"mkdir -p {directory}",
                f"(cd {directory} && {ihp_generate(*arguments, up=up)} && {ihp_magic('input/post.tcl', up=up)})"]

    def pcell(directory: str, length: str, width: str) -> str:
        # KLayout's output goes to a log, printed on stderr when the driver fails (capture.py shows stderr).
        log = f"{directory}/pcell.log"
        return (f"klayout -b -r input/ihp_pcell.py -rd klayout={IHP_KL} -rd lyp={IHP_LYP} -rd length={length} "
                f"-rd width={width} -rd output={directory}/pcell.gds > {log} 2>&1 || {{ cat {log} >&2; exit 1; }}")

    def xor(directory: str, name: str) -> str:
        return (f"klayout -b -r input/xor_layers.py -rd a={directory}/sealring_complete.gds "
                f"-rd b={directory}/pcell.gds -rd align=8/0 -rd out=xor_{name}.txt")

    body = [*magic_run("sq", "1917.8"), *magic_run("rect", "917.8", "2917.8"), pcell("sq", "2000", "2000"),
            pcell("rect", "1000", "3000"), xor("sq", "2000x2000"), xor("rect", "1000x3000")]
    # Round 3 (task 6.4, Q-TAPEOUT-13 Verified): the default ring is the PCell (cell `sealring`, a GDS-backed
    # vendor view), written as pcell.gds for both dies; `-magic` gives the Magic assembly for the square die.
    hef = ["set ::recipes [sealring recipes]", "file mkdir sq rect",
           "sealring generate ihp-sg13g2 1917.8 -dir sq", "sealring generate ihp-sg13g2 917.8 2917.8 -dir rect",
           "load sq/sealring", "gds write sq/pcell", "load (UNNAMED)", "cellname delete sealring",
           "load rect/sealring", "gds write rect/pcell",
           "sealring generate ihp-sg13g2 1917.8 -magic -dir sq", "cd sq", "source ../input/post.tcl"]
    outputs = [Output("xor_2000x2000.txt", "xor_2000x2000.txt", "bytes"),
               Output("xor_1000x3000.txt", "xor_1000x3000.txt", "bytes"),
               *gds_outputs("sq/pcell.gds"), *gds_outputs("rect/pcell.gds"),
               *gds_outputs("sq/sealring_complete.gds"), *gds_outputs("rect/sealring_complete.gds")]
    return SealCase(7, [R_IHP_ASSEMBLY, R_IHP_CELLS], description, SH, IHP_HEFESTO, outputs,
                    files={"reference.sh": shell(case_id, description, body),
                           "post.tcl": tcl(case_id, "extent and GDS of sealring_complete", IHP_POST),
                           "ihp_pcell.py": IHP_PCELL_PY, "xor_layers.py": XOR_LAYERS_PY,
                           "hefesto.tcl": tcl(case_id, "Hefesto's default IHP ring for the 2 x 2 mm die", hef)},
                    external=[IHP_EXTERNAL, *kl_externals(IHP_KL_EXTERNAL)], env={**IHP_ENV, **KL_UTF8_ENV},
                    capture_blocked=blocked(BLOCKED_SETS),
                    notes=["Dies: the PCell gets the real width and height (sealring.py `length` is X, `width` is "
                           "Y, as LibreLane passes them: no swap); it draws its EdgeSeal boundary at the die edge "
                           "and its metal from edgeBox + 3 + 4.2 = 32.2 um inside (sg13g2_tech.json edgeBox 25 um). "
                           "The Magic frame W gives a metal1 box of W + 17.8 um (iwidth + 1400 units: corner and "
                           "side cells are 1440 units below their metal), so W = die - 82.2 um: 1917.8 and "
                           "917.8 x 2917.8. xor_layers.py also aligns the two metal1 (8/0) boxes.",
                           "Q-TAPEOUT-13 (task 2.6): an empty XOR on every layer of both dies keeps the Magic "
                           "assembly as the IHP ring; otherwise the PCell geometry becomes the default and "
                           "`-magic` gives the assembly. The square die also carries Q-TAPEOUT-33's behaviour.",
                           "KLayout runs only in the capture image (P-18); the replay compares Hefesto's ring "
                           "with the chosen reference only."],
                    inventory=("I: `generate_seal.py` (Magic) and the KLayout `sealring` PCell, 2 x 2 mm and "
                               "1 x 3 mm", "XOR per layer between the two references (Q-TAPEOUT-13); Hefesto "
                               "against the chosen one", f"{R_IHP_ASSEMBLY}; {R_IHP_CELLS} (Q-TAPEOUT-13)"))


# --- gf180mcu (KLayout) ------------------------------------------------------------------------------------

WAFER_SPACE_DIES = ("3932x5122", "1936x5122", "3932x2531", "1936x2531")  # template d99f6e1b slots 1x1 .. 0p5x0p5
GF_DIES = (*WAFER_SPACE_DIES, "500x500")


def gf_ring_command(output: str, die: str, input_gds: str = "input/chip_top.gds") -> str:
    width, height = die.split("x")
    return (f"klayout -b -r input/gf180_sealring.py -rd script={GF_SCRIPT} -rd input_gds={input_gds} "
            f"-rd output={output} -rd w={width} -rd h={height}")


def parallel(commands) -> list[str]:
    """Shell lines running ``commands`` at once and failing when any of them fails.

    Each gf180mcu ring is one single-threaded KLayout run of 4 to 20 minutes on the capture runner (golden run
    50963832550: TAPEOUT-SEAL-08 took 3776 s one after the other), and the runs share no files, so running
    them side by side gives the same outputs in about the time of the largest die.
    """
    lines = ["pids="]
    for command in commands:
        lines += [f"{command} &", 'pids="$pids $!"']
    lines += ["status=0", 'for pid in $pids; do wait "$pid" || status=1; done', 'exit "$status"']
    return lines


def seal_08() -> SealCase:
    case_id = "TAPEOUT-SEAL-08"
    description = ("gf180mcuD: the LibreLane-run KLayout sealring.py for the four wafer.space slots "
                   "(3932 x 5122, 1936 x 5122, 3932 x 2531, 1936 x 2531 um) and a 500 x 500 um die")
    body = parallel(gf_ring_command(f"ring_{die}.gds", die) for die in GF_DIES)
    hef = ["set ::recipes [sealring recipes]"]
    for die in GF_DIES:
        width, height = die.split("x")
        # Each ring is a read-only vendor view named `sealring`: load it from its folder, write it, then
        # leave it and delete it so the next folder's `sealring` is read (round 3).
        hef += [f"set cell [sealring generate gf180mcuD {width} {height} -outer -dir d_{die}]",
                f"load d_{die}/$cell", f"gds write ring_{die}", "load (UNNAMED)", "cellname delete $cell"]
    hef.append("quit -noprompt")
    outputs = [Output(f"ring_{die}.gds", f"ring_{die}.gds", DIGEST) for die in GF_DIES]
    return SealCase(8, [R_GF], description, SH, GF_HEFESTO, outputs,
                    files={"reference.sh": shell(case_id, description, body), "gf180_sealring.py": GF_SEALRING_PY,
                           "chip_top.gds": empty_top_gds("chip_top"),
                           "hefesto.tcl": tcl(case_id, "Hefesto's native gf180mcu rings", hef)},
                    external=[GF_EXTERNAL, *kl_externals(GF_KL_EXTERNAL)], env=dict(GF_ENV),
                    capture_blocked=blocked(BLOCKED_SETS),
                    notes=["Q-TAPEOUT-11: Hefesto's ring XORs to zero against each reference on every layer "
                           "(stream-geometry), GUARD_RING_MK 167/5 included and non-empty. Q-TAPEOUT-300: the "
                           "references are 4 to 40 MB, so expected/ keeps their stream-geometry-digest (per-layer "
                           "counts, area and SHA-256 of the stream-geometry text) and provenance.json the SHA-256 "
                           "of each raw stream. The slot sizes are "
                           "DIE_AREA of librelane/slots/slot_{1x1,0p5x1,1x0p5,0p5x0p5}.yaml of the template "
                           "d99f6e1b. The input layout is one empty cell, chip_top, which the script places the "
                           "ring cell `sealring` in at (0, 0)."],
                    inventory=("G: KLayout `sealring.py` (LibreLane KLayout.SealRing) for the four wafer.space "
                               "slots (3932 x 5122, 1936 x 5122, 3932 x 2531, 1936 x 2531 um) and 500 x 500 um",
                               "per-layer geometry (zero XOR), 167/5 present", f"{R_GF} (Q-TAPEOUT-11)"))


def seal_16() -> SealCase:
    case_id = "TAPEOUT-SEAL-16"
    description = ("gf180mcuD wrap for wafer.space: the reference ring for the 3932 x 5122 um die inserted into "
                   "proj_sealed, which places proj (3880 x 5070 um) at (26 um, 26 um)")
    body = [gf_ring_command("sealed.gds", "3932x5122", "input/proj_sealed.gds"),
            "klayout -b -r input/extent.py -rd gds=sealed.gds -rd out=extent.txt"]
    proj = ["load proj", "box 0um 0um 1um 1um", "paint metal1", "box 3879um 5069um 3880um 5070um", "paint metal1",
            "box 100um 100um 200um 200um", "paint metal1"]
    hef = ["set ::recipes [sealring recipes]", *proj, "set ::sealed [sealring wrap gf180mcuD]",
           "load $::sealed", "gds write sealed", "quit -noprompt"]
    outputs = [Output("sealed.gds", "sealed.gds", DIGEST)]
    return SealCase(16, [R_GF, R_WRAP], description, SH, GF_HEFESTO, outputs,
                    files={"reference.sh": shell(case_id, description, body), "gf180_sealring.py": GF_SEALRING_PY,
                           "extent.py": EXTENT_PY, "proj_sealed.gds": proj_gds(),
                           "hefesto.tcl": tcl(case_id, "sealring wrap gf180mcuD", hef)},
                    external=[GF_EXTERNAL, *kl_externals(GF_KL_EXTERNAL)], env=dict(GF_ENV),
                    capture_blocked=blocked(BLOCKED_SETS),
                    notes=["Q-TAPEOUT-300: the 40 MB reference is compared through its stream-geometry-digest.",
                           "Spec scenario \"Wrap a wafer.space chip\": extent 3932 x 5122 um (extent.txt is the "
                           "reference's; Hefesto's extent is part of the geometry comparison). The ring of the "
                           "pinned script is 16 um wide (draw_sealring.py sealring_edge_width); the wafer.space "
                           "26 um per side is the ring and the space inside it."],
                    inventory=("G: wrap: reference ring for the 3932 x 5122 um die + `proj` (3880 x 5070 um) at "
                               "(26, 26) um", "extent, geometry", f"{R_GF}; {R_WRAP}"))


# --- input validation (hand-derived) -----------------------------------------------------------------------

SEAL_09_RESULT = b"status 1\nminimum 1\nwritten 0\n"
SEAL_09_REASON = ("hand-derived oracle (design D14): the reference generator does not check its input (W = 20 gives "
                  "`array 0 -1 ...`), so the expected result is derived from requirement \"Seal ring input "
                  "validation\" by tools/golden/authoring/tapeout_seal_cases.py seal_09()")


def seal_09() -> SealCase:
    case_id = "TAPEOUT-SEAL-09"
    description = "sky130A W = 20 um: rejected with TAPEOUT-SEALRING-003, stating the 38 um minimum chip width"
    hef = ["set ::recipes [sealring recipes]",
           "set code [catch {sealring generate sky130A 20 20 -dir out} message]",
           "set f [open result.txt w]", "puts $f \"status $code\"",
           "puts $f \"minimum [regexp {\\m38(\\.0+)? ?(um|\\u00b5m|\\u03bcm)} $message]\"",
           "puts $f \"written [llength [glob -nocomplain out/*]]\"", "close $f", "quit -noprompt"]
    return SealCase(9, [R_VALIDATION], description, SH, SKY_HEFESTO,
                    [Output("result.txt", "result.txt", "bytes")],
                    files={"reference.sh": shell(case_id, "not run (hand-derived oracle)", ["exit 0"]),
                           "hefesto.tcl": tcl(case_id, description, hef)},
                    external=[SKY_EXTERNAL], env=dict(SKY_ENV), hand_derived=SEAL_09_REASON,
                    expected={"result.txt": SEAL_09_RESULT},
                    notes=["Arithmetic (spec \"sky130 seal ring dimensions\" and \"Seal ring input validation\"): "
                           "W = 20 gives fwidth = 20 + 12 = 32 um and nslotsX = trunc((32 - 25)/25) - 1 = -1 < 0. "
                           "nslots >= 0 needs trunc((fwidth - 25)/25) >= 1, i.e. fwidth >= 50 um, so the minimum "
                           "chip width is 50 - 12 = 38 um. result.txt: the command fails (status 1), states 38 um, "
                           "and writes nothing. The code TAPEOUT-SEALRING-003 is not in the Tcl error (a raised "
                           "diagnostic's code reaches neither the message nor errorCode); the unit tests check it."],
                    inventory=("S: W = 20", "error with the minimum width (hand-derived oracle: 38 um)",
                               R_VALIDATION))


# --- DRC cleanliness (design D12, Q-TAPEOUT-43) ------------------------------------------------------------

def drc_case(number: int, *, description: str, reference_head: list[str], rc: str, hefesto_args: list[str],
             ring: str, generate: str, chip: tuple[str, str], offset: str, external: list[dict],
             env: dict, notes: list[str], blocked_by: list[str], inventory: tuple[str, str, str],
             extra_files: dict | None = None, masks: tuple[str, ...] = CONSOLE_MASKS) -> SealCase:
    """A sealed test chip, Magic's DRC of it (stdout compared with drc-console): the reference seals with the
    reference ring, Hefesto with its own (`sealring generate`), then both run input/drc.tcl."""
    case_id = f"TAPEOUT-SEAL-{number:02d}"
    body = [*reference_head, f"exec magic -dnull -noconsole -rcfile {rc} input/commands.tcl"]
    reference = [f"set ::ring_cell {ring}", "source input/drc.tcl"]
    hef = ["set ::recipes [sealring recipes]", f"set ::ring_cell [{generate}]", "source input/drc.tcl"]
    files = {"reference.sh": shell(case_id, description, body),
             "commands.tcl": tcl(case_id, "the reference ring, then drc.tcl", reference),
             "hefesto.tcl": tcl(case_id, "Hefesto's ring, then drc.tcl", hef),
             "chip.tcl": chip_tcl(case_id, *chip), "drc.tcl": drc_tcl(case_id, offset), **(extra_files or {})}
    return SealCase(number, [R_DRC], description, SH, hefesto_args, console_outputs(masks), files=files,
                    external=external, env=env, notes=notes, capture_blocked=blocked_by, inventory=inventory)


def seal_13() -> SealCase:
    return drc_case(
        13, description="sky130A: Magic DRC of a 100 x 100 um test chip sealed by sky130_gen_sealring.py 100 100",
        reference_head=[sky_generate("100", "100", ".", log="generate.log")], rc=SKY_RC, hefesto_args=SKY_HEFESTO,
        ring="advSeal_6um_gen", generate="sealring generate sky130A 100 100 -dir .", chip=("100", "100"),
        offset="6", external=[SKY_EXTERNAL], env=dict(SKY_ENV), blocked_by=[],
        notes=["Q-TAPEOUT-43 (a): Hefesto's DRC of the chip sealed by its own ring must print what Magic prints "
               "for the chip sealed by the reference ring (drc check, drc listall why, drc count total). The chip "
               "has one metal1 spacing violation (0.1 um) so the result is not empty."],
        inventory=("S: Magic DRC of a 100 x 100 um chip sealed by the reference generator (D12)",
                   "`drc check`, `drc listall why`, `drc count total` (`drc-console`)", f"{R_DRC} (Q-TAPEOUT-43)"))


def seal_17() -> SealCase:
    return drc_case(
        17, description="ihp-sg13g2: Magic DRC of a 300 x 400 um test chip sealed by generate_seal.py 300 400",
        reference_head=[ihp_generate("300", "400")], rc=IHP_RC, hefesto_args=IHP_HEFESTO,
        ring="sealring_complete", generate="sealring generate ihp-sg13g2 300 400 -magic -dir .", chip=("300", "400"),
        offset="16.1", external=[IHP_EXTERNAL], env=dict(IHP_ENV), blocked_by=[],
        notes=["The chip sits at (16.1 um, 16.1 um): the ring band is 2140 units (the cells' FIXED_BBOX from -1440 "
               "to 700) plus half the 10.8 um separation, 3220 units at 5 nm. A non-square frame avoids "
               "Q-TAPEOUT-33's square-frame gap. Captured in round 2 (task 2.5)."],
        inventory=("I: Magic DRC of a 300 x 400 um chip sealed by `generate_seal.py`", "`drc-console`",
                   f"{R_DRC} (Q-TAPEOUT-43)"))


def seal_18() -> SealCase:
    return drc_case(
        18, description="gf180mcuD: Magic DRC of a 200 x 200 um test chip sealed by the reference ring for a "
                        "252 x 252 um die (gds read)",
        reference_head=[gf_ring_command("ring.gds", "252x252", "input/ring_top.gds")], rc=GF_RC,
        hefesto_args=GF_HEFESTO, ring="sealring", generate="sealring generate gf180mcuD 252 252 -outer -dir .",
        chip=("200", "200"), offset="26", external=[GF_EXTERNAL, *kl_externals(GF_KL_EXTERNAL)], env=dict(GF_ENV),
        blocked_by=blocked(BLOCKED_SETS), masks=(*CONSOLE_MASKS, GDS_READ_MASK),
        notes=["The reference ring (cell `sealring` in ring_top, written by the pinned script) is read into Magic "
               "with `gds read ring.gds` (commands.tcl); the chip sits at the wafer.space offset, 26 um. "
               "GDS_READ_MASK absorbs only the read's lines (Q-TAPEOUT-303)."],
        inventory=("G: Magic DRC of a 200 x 200 um chip sealed by the reference ring (252 x 252 um die)",
                   "`drc-console`", f"{R_DRC} (Q-TAPEOUT-43)"),
        extra_files={"gf180_sealring.py": GF_SEALRING_PY, "ring_top.gds": empty_top_gds("ring_top"),
                     "commands.tcl": tcl("TAPEOUT-SEAL-18", "the reference ring, then drc.tcl",
                                         ["gds read ring.gds", "set ::ring_cell sealring", "source input/drc.tcl"])})


# The gf180mcu deck's options on both rings (tools/golden/sealring_validate.py DECKS mirrors them).
GF_DECK_OPTIONS = "-rd variant=D -rd run_mode=flat -rd threads=1 -rd decks=all,-density,-antenna,-dnwell,-ldnmos,-ldpmos,-lvpwell,-nat,-nwell"


def rules_line(pdk: str) -> str:
    return f"python3 input/lyrdb_rules.py {pdk}.lyrdb > rules_{pdk}.txt"


def seal_14() -> SealCase:
    case_id = "TAPEOUT-SEAL-14"
    description = ("sealring-validate (CI only, task 2.7): the PDKs' KLayout DRC decks on the reference rings; "
                   "Hefesto's rings may report no rule these do not")
    sky_deck = SKY_DECK
    # Each deck's rules list is written right after it, so a deck that stops leaves the earlier lists.
    body = [sky_generate("1000", "1000", "sky", log="sky.log"),
            f"klayout -b -r {sky_deck} -rd input=sky/advSeal_6um_gen.gds -rd top_cell=advSeal_6um_gen "
            "-rd report=$PWD/sky130A.lyrdb -rd feol=true -rd beol=true -rd offgrid=true -rd seal=true "
            "-rd floating_met=false",
            rules_line("sky130A"),
            "mkdir -p ihp",
            f"(cd ihp && {ihp_generate('1917.8', up='../')} && {ihp_magic('input/post.tcl', up='../')})",
            f"klayout -b -r {IHP_KL}/tech/drc/ihp-sg13g2.drc -rd input=ihp/sealring_complete.gds "
            "-rd topcell=sealring_complete -rd report=$PWD/ihp-sg13g2.lyrdb -rd run_mode=deep",
            rules_line("ihp-sg13g2"),
            # The gf180mcu script reads PDK_ROOT and PDK (LibreLane sets both); the case sets only PDK_ROOT.
            "PDK=gf180mcuD " + gf_ring_command("gf180.gds", "3932x5122"),
            # gf180mcu.drc in `deep` mode stops in KLayout 0.30.0 ("Heap lost: the DeepShapeStore container no
            # longer exists", sealring-validate run 50036247801): flat and one thread, as TAPEOUT-SIGNOFF-10, without
            # the density deck (a bare ring has no density to meet) and without the decks that need the deck's
            # connectivity, which KLayout 0.30.0 cannot run here: antenna (`evaluate_nets` is undefined, run
            # 50253228608) and the well decks (DN.1 stops on `nets`, run 50244979808). The rings draw no well.
            f"klayout -b -r {GF_KL}/tech/drc/gf180mcu.drc -rd input=gf180.gds -rd topcell=chip_top "
            f"-rd report=$PWD/gf180mcuD.lyrdb {GF_DECK_OPTIONS}",
            rules_line("gf180mcuD")]
    hef = ["set ::recipes [sealring recipes]", "sealring generate sky130A 1000 1000 -dir sky",
           "file mkdir ihp", "sealring generate ihp-sg13g2 1917.8 -magic -dir ihp",
           "set cell [sealring generate gf180mcuD 3932 5122 -outer -dir gf]", "load gf/$cell", "gds write gf180",
           "quit -noprompt"]
    outputs = [Output(f"rules_{pdk}.txt", f"rules_{pdk}.txt", "bytes")
               for pdk in ("sky130A", "ihp-sg13g2", "gf180mcuD")]
    return SealCase(14, [R_DRC], description, SH, magic_args(SKY_RC, trust="sky130A"), outputs,
                    files={"reference.sh": shell(case_id, description, body),
                           "post.tcl": tcl(case_id, "extent and GDS of sealring_complete", IHP_POST),
                           "gf180_sealring.py": GF_SEALRING_PY, "chip_top.gds": empty_top_gds("chip_top"),
                           "lyrdb_rules.py": LYRDB_RULES_PY,
                           "hefesto.tcl": tcl(case_id, "Hefesto's rings for the decks", hef)},
                    external=[SKY_EXTERNAL, IHP_EXTERNAL, GF_EXTERNAL, *kl_externals(IHP_KL_EXTERNAL, GF_KL_EXTERNAL, KL_DECK_EXTERNAL)],
                    env={"PDK_ROOT": "{work}/input/pdk", "MAGTYPE": "mag"},
                    capture_blocked=blocked(BLOCKED_SETS),
                    notes=["Not a replay case: the sealring-validate mode of golden-capture.yml "
                           "(tools/golden/sealring_validate.py produce/check, round 3) runs the same decks on "
                           "Hefesto's rings (hefesto.tcl's three generations, each in its own technology) and fails "
                           "when a rule is reported for Hefesto's ring and not in rules_<pdk>.txt (design D12).",
                           "The sky130 deck is mpw_precheck 0941bdc1 checks/tech-files/sky130A_mr.drc, which open_pdks "
                           "installs byte for byte; the capture image holds it (pins.toml "
                           "[pdk_scripts.sealring_sky130_deck])."],
                    inventory=("all: `sealring-validate` (CI only): the KLayout decks on the reference and Hefesto "
                               "rings", "rule names reported (Hefesto's a subset of the reference's)",
                               f"{R_DRC} (Q-TAPEOUT-43)"))


def seal_15() -> SealCase:
    sky130b = {"source": "pdk", "path": "sky130A/libs.tech/magic/seal_ring_generator",
               "to": "pdk/sky130B/libs.tech/magic/seal_ring_generator"}
    case = sky_generation_case(
        15, ["1000", "1000"], "sealring generate sky130B 1000 1000 -dir out",
        requirements=[R_DIMS, R_ASSEMBLY],
        description="sky130B: sky130_gen_sealring.py 1000 1000 out from sky130B/libs.tech/magic/seal_ring_generator",
        notes=["sky130B's seal_ring_generator is the same directory as sky130A's (open_pdks sky130/Makefile.in:1042 "
               "copies custom/scripts/seal_ring_generator into every variant; byte-identical in the ciel 5740c4a8 "
               "release), so the sky130 data set's copy is staged as sky130B's. The script writes `tech sky130A` "
               "in the abstract view for every variant (line 263; the corner abstract template says sky130A too): "
               "the expected files show it, against the spec's `tech <variant>` (reported for a decision).",
               "Hefesto's replay needs a sky130B technology (no data set holds sky130B/libs.tech/magic yet)."],
        inventory=("S: `sky130_gen_sealring.py 1000 1000 out` with sky130B", "as TAPEOUT-SEAL-01 (the abstract's "
                   "`tech` line)", f"{R_DIMS}; {R_ASSEMBLY}"),
        variant_gen=f"{PDK}/sky130B/libs.tech/magic/seal_ring_generator/sky130_gen_sealring.py")
    case.external.append(sky130b)
    case.env["PDK"] = "sky130B"
    return case


def all_cases() -> list[SealCase]:
    return sorted([seal_01(), seal_02(), seal_03(), seal_04(), seal_05(), seal_06(), seal_07(), seal_08(), seal_09(),
                   seal_10(), seal_11(), seal_12(), seal_13(), seal_14(), seal_15(), seal_16(), seal_17(),
                   seal_18()], key=lambda c: c.number)


# --- writing -----------------------------------------------------------------------------------------------

def _q(text: str) -> str:
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def _qlist(items) -> str:
    return "[" + ", ".join(_q(i) for i in items) + "]"


def _output_toml(out: Output) -> str:
    display = f"display = {_q(out.display)}\n" if out.display else ""
    return (f"\n[[outputs]]\nname = {_q(out.name)}\nsource = {_q(out.source)}\ncomparator = {_q(out.comparator)}\n"
            f"masks = {_qlist(out.masks)}\n{display}")


def _table(name: str, rows: dict) -> str:
    return f"\n[{name}]\n" + "".join(f"{k} = {_q(v)}\n" for k, v in rows.items())


def _head(case: SealCase) -> list[str]:
    origin = ("expected/ is hand-derived: written by this driver, never by capture.py." if case.hand_derived else
              "Inputs only: expected/ is written by capture.py in CI (golden-capture.yml).")
    return [HEADER, "#", f"# {case.id} (TAPEOUT/CASES.md; openspec/changes/m13-tapeout-sealring design D14). {origin}",
            f"# Generated by {DRIVER}.", *(f"# {note}" for note in case.notes), ""]


def case_toml(case: SealCase) -> str:
    lines = [*_head(case), "schema = 1", f"id = {_q(case.id)}", 'area = "TAPEOUT"', f"capability = {_q(CAPABILITY)}",
             f"requirements = {_qlist(case.requirements)}", 'tool = "magic"', f"description = {_q(case.description)}"]
    if case.capture_blocked:
        lines.append(f"capture_blocked = {_q('; '.join(case.capture_blocked))}")
    if case.hand_derived:
        lines.append(f"hand_derived = {_q(case.hand_derived)}")
    text = "\n".join(lines) + "\n"
    script = "input/reference.sh" if "reference.sh" in case.files else case.reference_argv[-1]
    text += f'\n[reference]\nscript = {_q(script)}\nargv = {_qlist(case.reference_argv)}\n'
    text += f"\n[hefesto]\nargs = {_qlist(case.hefesto_args)}\nrequires_commands = {_qlist(case.requires)}\n"
    if case.env:
        text += _table("env", case.env)
    for ext in case.external:
        text += "\n[[external]]\n" + "".join(f"{k} = {_q(v)}\n" for k, v in ext.items())
    return text + "".join(_output_toml(out) for out in case.outputs)


def provenance(case: SealCase) -> str:
    """provenance.json of a hand-derived case (as authoring/netlist_cases.py writes NL-CHK-01's)."""
    data = {"schema": 1, "case": case.id, "area": "TAPEOUT", "tool": "magic", "tool_version": "8.3.694",
            "tool_commit": "fc5daa9e2856b89a0a3056f296ded1fd4474e39e", "reference_captured": False,
            "hand_derived": {"reason": case.hand_derived, "decisions": ["Q-TAPEOUT-41"],
                             "derivation": f"{DRIVER} seal_09()"},
            "outputs": {name: hashlib.sha256(body).hexdigest() for name, body in sorted(case.expected.items())}}
    return json.dumps(data, indent=2) + "\n"


def files_of(case: SealCase) -> dict[str, str | bytes]:
    out: dict[str, str | bytes] = {"case.toml": case_toml(case)}
    out.update({f"input/{name}": body for name, body in case.files.items()})
    if case.hand_derived:
        out.update({f"expected/{name}": body for name, body in case.expected.items()})
        out["expected/provenance.json"] = provenance(case)
    return out


def _differs(path: Path, body: str | bytes) -> bool:
    if not path.is_file():
        return True
    return path.read_bytes() != (body if isinstance(body, bytes) else body.encode("utf-8"))


def write(cases: list[SealCase], check: bool = False, root: Path = CASES) -> list[str]:
    """Write the cases under ``root`` (or, with ``check``, list the files that differ)."""
    stale = []
    for case in cases:
        for rel, body in files_of(case).items():
            path = root / case.id / rel
            if not _differs(path, body):
                continue
            stale.append(f"{case.id}/{rel}")
            if not check:
                path.parent.mkdir(parents=True, exist_ok=True)
                if isinstance(body, bytes):
                    path.write_bytes(body)
                else:
                    path.write_text(body, encoding="utf-8", newline="")
    return stale


# --- inventory rows ----------------------------------------------------------------------------------------

SEAL_ROW = re.compile(r"^\| (?:TAPEOUT-)?SEAL-\d\d \|")


def inventory_rows(cases: list[SealCase]) -> list[str]:
    return [f"| {c.id} | {CAPABILITY} | {c.inventory[0]} | {c.inventory[1]} | {c.inventory[2]} |" for c in cases]


def inventory_text(text: str, cases: list[SealCase]) -> str:
    """``text`` (CASES.md) with its block of SEAL rows replaced by the rows of ``cases``, in place."""
    lines = text.split("\n")
    indexes = [i for i, line in enumerate(lines) if SEAL_ROW.match(line)]
    if not indexes or indexes != list(range(indexes[0], indexes[-1] + 1)):
        raise ValueError(f"{INVENTORY}: the SEAL rows must form one block")
    return "\n".join([*lines[:indexes[0]], *inventory_rows(cases), *lines[indexes[-1] + 1:]])


def write_inventory(cases: list[SealCase], check: bool = False, path: Path = INVENTORY) -> bool:
    """Rewrite the SEAL rows of CASES.md; True when they differed."""
    text = path.read_text(encoding="utf-8")
    updated = inventory_text(text, cases)
    if updated != text and not check:
        path.write_text(updated, encoding="utf-8")
    return updated != text


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="list stale files, write nothing")
    args = parser.parse_args(argv)
    cases = all_cases()
    stale = write(cases, check=args.check)
    if write_inventory(cases, check=args.check):
        stale.append(str(INVENTORY.relative_to(REPO)))
    for path in stale:
        print(path)
    return 1 if (args.check and stale) else 0


if __name__ == "__main__":
    sys.exit(main())

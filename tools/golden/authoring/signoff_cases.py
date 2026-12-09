# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the sign-off golden cases TAPEOUT-SIGNOFF-01..22 (m13-tapeout-signoff task 6.1, design D12).

Each case is ``tests/golden/TAPEOUT/TAPEOUT-SIGNOFF-NN/`` with:

* ``input/``: the layouts (GDS, ``.gds.gz``, OASIS), LEF, DEF, Verilog, netlists, Magic scripts and report
  sidecars the case reads. Every file is generated here, deterministically: GDS through ``gdsgen.py`` (all
  dates zero), OASIS through ``oasgen.py``, ``.gds.gz`` with stored deflate blocks and a zero mtime, text
  files as written below. Nothing is copied from the program prechecks (licence boundary, design D2): the
  Tiny Tapeout pin template of -05 and -08 is a Hefesto-authored DEF in the template's format.
* ``cmd.json``: what the case runs. ``runs`` are the Hefesto sign-off runs (the ``signoff`` command line
  and, where it applies, the ``hefesto-cli --signoff`` vector; ``{work}`` is the work directory, the case's
  ``input/`` is copied to ``{work}/input``). ``reference`` lists the reference steps of the CI-only
  ``signoff-ref`` job (``tools/golden/signoff_ref/run.py``): a program precheck's named check function or
  script run through KLayout 0.30.0's Python (``klayout -b -r``), a PDK deck, Magic 8.3.694 or netgen.
  Placeholders: ``{input}`` the work copy of ``input/``, ``{out}`` the step's output directory,
  ``{pdk_root}`` the PDK root of the pinned trees, ``{<repo>}`` a precheck checkout.
* ``oracle.json`` (hand-oracle cases): the expected results, per run, in the subset form that
  ``compare/signoff_results.py`` (``signoff-results-subset``) checks against a run's ``results.json``.
* ``README.md``: the case, its reference, what is compared and the derivation of every hand oracle.
* ``expected/``: the reference outputs, written only by the ``signoff-ref`` capture in CI (never here).

The PDK version hashes are those of the TAPEOUT inventory, the pins of ``scripts/fetch_pdk.py``.

Run ``python3 tools/golden/authoring/signoff_cases.py`` to (re)write every case and the TAPEOUT-SIGNOFF rows
of ``tests/golden/TAPEOUT/CASES.md``; ``--check`` only reports files that differ. ``expected/`` is never
touched.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import zlib
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(REPO / "scripts"))

import gdsgen as g  # noqa: E402
import oasgen as o  # noqa: E402
from fetch_pdk import DATA_SETS  # noqa: E402

GOLDEN = REPO / "tests" / "golden" / "TAPEOUT"
INVENTORY = GOLDEN / "CASES.md"
CAPABILITY = "tapeout-signoff-checklist"
PREFIX = "TAPEOUT-SIGNOFF-"

PDKS = {
    "sky130A": {"family": "sky130", "variant": "sky130A", "version": DATA_SETS["sky130"].version},
    "gf180mcuD": {"family": "gf180mcu", "variant": "gf180mcuD", "version": DATA_SETS["gf180mcu"].version},
    "ihp-sg13g2": {"family": "ihp-sg13g2", "variant": "ihp-sg13g2", "version": DATA_SETS["ihp"].version},
}

# GDS layer/datatype pairs, checked against each PDK's .lyp at the pins (sky130A.lyp, gf180mcu.lyp, sg13g2.lyp).
SKY = {"diff": (65, 20), "poly": (66, 20), "licon": (66, 44), "li1": (67, 20), "mcon": (67, 44),
       "met1": (68, 20), "met1_bad": (68, 99), "met4": (71, 20), "met4_pin": (71, 16), "met5": (72, 20),
       "nsdm": (93, 44), "npc": (95, 20), "prbnd": (235, 4)}
GF = {"comp": (22, 0), "poly2": (30, 0), "nplus": (32, 0), "contact": (33, 0), "metal1": (34, 0),
      "metaltop": (53, 0), "pr_bndry": (0, 0), "guard_ring_mk": (167, 5)}
IHP = {"metal2": (10, 0), "prbnd": (189, 4)}

TT_DIE = (161000, 111520)      # Tiny Tapeout sky130 1x1 tile, nm (tile_sizes "0 0 161.00 111.52")
WS_DIE = (3932000, 5122000)    # wafer.space user die (3880 + 2*26) x (5070 + 2*26) um, in nm
WS_SLOTS = {"1x1": (1, 1), "0p5x1": (2, 1), "1x0p5": (1, 2), "0p5x0p5": (2, 2)}
SAW_STREET = 60000


def waferspace_slot(slot: str) -> tuple[int, int]:
    """Required die of a wafer.space slot in nm: (die - (div - 1) * 60 um) / div per axis."""
    div_x, div_y = WS_SLOTS[slot]
    return (WS_DIE[0] - (div_x - 1) * SAW_STREET) // div_x, (WS_DIE[1] - (div_y - 1) * SAW_STREET) // div_y


# --- layout helpers ------------------------------------------------------------------------------------------

def rect(layer: tuple[int, int], x1: int, y1: int, x2: int, y2: int) -> bytes:
    return g.rect(layer[0], layer[1], x1, y1, x2, y2)


def gds(*structures: bytes) -> bytes:
    """A stream with 1 nm database units (UNITS 0.001 1e-9) and every date zero."""
    return g.library("signoff", list(structures))


def cell(name: str, *elements: bytes) -> bytes:
    return g.structure(name, list(elements))


def frame(layer: tuple[int, int], width: int, height: int, ring: int) -> list[bytes]:
    """Four rectangles forming a ring of width ``ring`` around (0, 0)-(width, height)."""
    return [rect(layer, 0, 0, width, ring), rect(layer, 0, height - ring, width, height),
            rect(layer, 0, ring, ring, height - ring), rect(layer, width - ring, ring, width, height - ring)]


def tile(top: str, *elements: bytes, die: tuple[int, int] = TT_DIE, boundary: bool = True) -> list[bytes]:
    """The top structure of a sky130 tile: prBoundary over the die, then ``elements``."""
    head = [rect(SKY["prbnd"], 0, 0, *die)] if boundary else []
    return [cell(top, *head, *elements)]


def ws_chip(top: str, slot: str, *elements: bytes, seal: bool = True) -> bytes:
    """A wafer.space gf180mcuD chip of ``slot`` size: PR_bndry, the seal-ring marker frame on 167/5
    (26 um wide, the seal ring size of the slot formula) and ``elements``."""
    width, height = waferspace_slot(slot)
    ring = frame(GF["guard_ring_mk"], width, height, 26000) if seal else []
    return gds(cell(top, rect(GF["pr_bndry"], 0, 0, width, height), *ring, *elements))


def gz_stored(data: bytes) -> bytes:
    """``data`` as a gzip member with stored deflate blocks, mtime 0, XFL 0 and OS 255.

    Built by hand: ``gzip.compress`` stamps a different XFL and OS byte depending on the
    Python version and platform (3.11-3.12 hand the header to zlib), so the bytes would
    differ between this Mac and the CI runners.
    """
    header = bytes([0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 0, 0xFF])
    blocks = bytearray()
    chunks = [data[i:i + 0xFFFF] for i in range(0, len(data), 0xFFFF)] or [b""]
    for index, chunk in enumerate(chunks):
        final = 1 if index == len(chunks) - 1 else 0
        blocks += bytes([final]) + struct.pack("<HH", len(chunk), len(chunk) ^ 0xFFFF) + chunk
    trailer = struct.pack("<II", zlib.crc32(data) & 0xFFFFFFFF, len(data) & 0xFFFFFFFF)
    return header + bytes(blocks) + trailer


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


# --- text inputs ---------------------------------------------------------------------------------------------

TEMPLATE_PINS = (  # name, centre x, centre y (nm): a 300 x 1000 nm met4 port, as the template format writes it
    ("clk", 150000, 111020), ("ena", 145000, 111020), ("ui_in[0]", 140000, 111020), ("uo_out[0]", 20000, 500))


def template_def() -> str:
    """A Hefesto-authored pin template in the Tiny Tapeout template DEF format (tt pin_check's parser)."""
    lines = ["VERSION 5.8 ;", 'DIVIDERCHAR "/" ;', 'BUSBITCHARS "[]" ;', "DESIGN tt_um_template ;",
             "UNITS DISTANCE MICRONS 1000 ;", f"DIEAREA ( 0 0 ) ( {TT_DIE[0]} {TT_DIE[1]} ) ;",
             "COMPONENTS 0 ;", "END COMPONENTS", f"PINS {len(TEMPLATE_PINS)} ;"]
    for name, x, y in TEMPLATE_PINS:
        direction = "OUTPUT" if name.startswith("uo_") else "INPUT"
        lines += [f"    - {name} + NET {name} + DIRECTION {direction} + USE SIGNAL", "      + PORT",
                  "        + LAYER met4 ( -150 -500 ) ( 150 500 )", f"        + PLACED ( {x} {y} ) N ;"]
    lines += ["END PINS", "END DESIGN"]
    return "\n".join(lines) + "\n"


def um(value: int) -> str:
    return f"{value / 1000:.3f}"


def lef_pin(name: str, use: str | None, x1: int, y1: int, x2: int, y2: int, direction: str = "INPUT") -> list[str]:
    body = [f"  PIN {name}", f"    DIRECTION {direction} ;"]
    if use:
        body.append(f"    USE {use} ;")
    return body + ["    PORT", "      LAYER met4 ;", f"        RECT {um(x1)} {um(y1)} {um(x2)} {um(y2)} ;",
                   "    END", f"  END {name}"]


POWER_RECTS = {"VGND": (1000, 5000, 2500, 106520), "VDPWR": (4000, 5000, 5500, 106520)}


def pins_lef() -> str:
    """-08: the template's pins with uo_out[0] missing, ui_in[0] moved 1 um right, VGND without USE GROUND."""
    lines = ["VERSION 5.7 ;", "MACRO tt_um_pins", "  CLASS BLOCK ;", "  ORIGIN 0.000 0.000 ;",
             f"  SIZE {um(TT_DIE[0])} BY {um(TT_DIE[1])} ;"]
    for name, x, y in TEMPLATE_PINS:
        if name == "uo_out[0]":
            continue
        shift = 1000 if name == "ui_in[0]" else 0
        lines += lef_pin(name, "SIGNAL", x - 150 + shift, y - 500, x + 150 + shift, y + 500)
    lines += lef_pin("VGND", None, *POWER_RECTS["VGND"], direction="INOUT")
    lines += lef_pin("VDPWR", "POWER", *POWER_RECTS["VDPWR"], direction="INOUT")
    return "\n".join(lines + ["END tt_um_pins", "END LIBRARY"]) + "\n"


PINS_VERILOG = """// Hefesto-authored Tiny Tapeout top for TAPEOUT-SIGNOFF-08
module tt_um_pins (
    input  wire VGND,
    input  wire VDPWR,
    input  wire clk,
    input  wire ena,
    input  wire [7:0] ui_in,
    output wire [7:0] uo_out
);
  assign uo_out = ui_in;
endmodule
"""

SCHEMATIC = """* TAPEOUT-SIGNOFF-14 reference netlist: a two-stage buffer
.subckt buf A Y VPWR VGND
XM1 mid A VGND VGND sky130_fd_pr__nfet_01v8 w=0.42 l=0.15
XM2 mid A VPWR VPWR sky130_fd_pr__pfet_01v8_hvt w=0.84 l=0.15
XM3 Y mid VGND VGND sky130_fd_pr__nfet_01v8 w=0.42 l=0.15
XM4 Y mid VPWR VPWR sky130_fd_pr__pfet_01v8_hvt w=0.84 l=0.15
.ends
"""

# The layout side of -14: the same devices with net `mid` merged into `Y` (one net fewer).
LAYOUT_NETLIST = """* TAPEOUT-SIGNOFF-14 layout netlist: net mid merged into Y
.subckt buf A Y VPWR VGND
XM1 Y A VGND VGND sky130_fd_pr__nfet_01v8 w=0.42 l=0.15
XM2 Y A VPWR VPWR sky130_fd_pr__pfet_01v8_hvt w=0.84 l=0.15
XM3 Y Y VGND VGND sky130_fd_pr__nfet_01v8 w=0.42 l=0.15
XM4 Y Y VPWR VPWR sky130_fd_pr__pfet_01v8_hvt w=0.84 l=0.15
.ends
"""


# -14's netgen script, run as `netgen -batch source input/lvs.tcl` in the step directory (the lvs_cases.py
# pattern): the command's Tcl return code and value are printed, comp.out and comp.json written there.
LVS_TCL = """# TAPEOUT-SIGNOFF-14 (tools/golden/authoring/signoff_cases.py)
set setup [file join $::env(PDK_ROOT) sky130A libs.tech netgen sky130A_setup.tcl]
set code [catch {lvs {input/layout.spice buf} {input/schematic.spice buf} $setup comp.out -json} result]
puts "signoff-ref lvs code $code: $result"
exit 0
"""


def antenna_tcl(top: str) -> str:
    """Magic script of -12: read, extract, antennacheck; the feedback list saved as the result."""
    return "\n".join([
        f"# TAPEOUT-SIGNOFF-12: Magic antennacheck on {top}",
        f"gds read input/{top}.gds", f"load {top}", "select top cell", "extract do local", "extract all",
        "feedback clear", "antennacheck", f"feedback save {top}.feedback.tcl",
        f'puts stdout "signoff-ref antenna {top} [feedback count]"', "quit -noprompt", ""])


# --- reference steps -----------------------------------------------------------------------------------------

def tt_check(name: str, function: str, *args, pdk: str = "sky130A", module: str = "precheck/precheck.py",
             keep: tuple = ()) -> dict:
    """A tt-support-tools check function, called in KLayout's Python from the precheck directory (its
    Magic and KLayout sub-runs find ``magic_drc.tcl`` and ``tech-files/`` there); reports go to {out}."""
    return {"name": name, "kind": "python", "repo": "tt_support_tools", "module": module, "function": function,
            "args": list(args), "cwd": "precheck", "env": {"PDK": pdk, "PDK_ROOT": "{pdk_root}"},
            "patch": {"REPORTS_PATH": "{out}"}, "keep": list(keep)}


def mpw_check(name: str, module: str, function: str, *args, keep: tuple = ()) -> dict:
    return {"name": name, "kind": "python", "repo": "mpw_precheck", "module": module, "function": function,
            "args": list(args), "cwd": ".", "env": {"PDK_ROOT": "{pdk_root}"}, "patch": {}, "keep": list(keep)}


def ws_script(name: str, script: str, *argv: str) -> dict:
    """A wafer.space precheck script (click command) run as __main__ in KLayout's Python."""
    return {"name": name, "kind": "python-script", "repo": "gf180mcu_precheck", "script": script,
            "argv": list(argv), "cwd": ".", "env": {"PDK_ROOT": "{pdk_root}"}}


def keep(source: str, to: str, fmt: str = "text", raw: bool = False) -> dict:
    """A file a step writes under {out} kept as expected/<to>: ``text`` (paths normalised), ``lyrdb``
    (normalised to <to>.json; ``raw`` also keeps the report itself)."""
    return {"from": source, "to": to, "format": fmt, "raw": raw}


# --- case model ----------------------------------------------------------------------------------------------

@dataclass
class Case:
    number: int
    title: str
    requirements: list[str]
    pdk: str
    summary: str            # input description for CASES.md
    capture: str            # what to capture (CASES.md)
    reference_text: str     # the reference, for the README
    compared: str           # what is compared, for the README
    files: dict[str, bytes] = field(default_factory=dict)
    runs: list[dict] = field(default_factory=list)
    reference: list[dict] = field(default_factory=list)
    oracle: list[dict] = field(default_factory=list)   # per run; empty: no hand oracle
    derivation: str = ""    # README section deriving the hand oracle
    notes: str = ""

    @property
    def id(self) -> str:
        return f"{PREFIX}{self.number:02d}"


def signoff_run(name: str, file: str, profile: str, *extra: str, cli: bool = True, settings: dict | None = None,
                overrides: dict | None = None, steps: list | None = None) -> dict:
    """One Hefesto run: the ``signoff run`` command and, when the CLI mode can express it, its
    ``hefesto-cli --signoff`` vector. ``settings`` are session settings (``signoff.klayout_path`` empty:
    no KLayout), ``overrides`` profile fields set for the case, ``steps`` later commands of the run."""
    out = f"{{work}}/out/{name}"
    command = ["signoff", "run", "-profile", profile, "-out", out, *extra, f"{{input}}/{file}"]
    run = {"name": name, "input": f"input/{file}", "profile": profile, "command": command,
           "cli": ["--signoff", f"{{input}}/{file}", "--profile", profile, "--out", out] if cli and not extra else None,
           "settings": settings or {"signoff.klayout_path": ""}}
    if overrides:
        run["profile_overrides"] = overrides
    if steps:
        run["steps"] = steps
    return run


def item(item_id: str, result: str, **fields) -> dict:
    return {"id": item_id, "result": result, **fields}


# --- the cases -----------------------------------------------------------------------------------------------

def case01() -> Case:
    leaf = cell("leaf", rect(SKY["met1"], 0, 0, 1000, 1000))
    two = gds(leaf, cell("alpha", g.sref("leaf", (0, 0))), cell("beta", g.sref("leaf", (5000, 0))))
    files = {"two_tops.gds": two, "no_top.gds": gds(), "template.def": template_def().encode()}
    ref = [mpw_check("mpw-topcell-two_tops", "checks/topcell_check/topcell.py", "check_top_cells", "{input}/two_tops.gds"),
           mpw_check("mpw-topcell-no_top", "checks/topcell_check/topcell.py", "check_top_cells", "{input}/no_top.gds"),
           ws_script("ws-check_top-two_tops", "scripts/klayout/check_top.py", "{input}/two_tops.gds", "--top", "alpha"),
           ws_script("ws-check_top-no_top", "scripts/klayout/check_top.py", "{input}/no_top.gds", "--top", "alpha"),
           tt_check("tt-boundary_check-two_tops", "boundary_check", "{input}/two_tops.gds", "{input}/template.def",
                    "sky130A"),
           tt_check("tt-boundary_check-no_top", "boundary_check", "{input}/no_top.gds", "{input}/template.def",
                    "sky130A")]
    oracle = [{"name": "two-tops", "exit_code": 1, "ready": False,
               "items": [item("top-cell", "fail", messages=["alpha", "beta"], offenders=[{"name": "alpha"}, {"name": "beta"}])],
               "rest": {"result": "not-run", "messages": ["not run: top-cell failed"]}},
              {"name": "no-top", "exit_code": 1, "ready": False,
               "items": [item("top-cell", "fail", offenders=[])],
               "rest": {"result": "not-run", "messages": ["not run: top-cell failed"]}}]
    return Case(
        1, "Top-cell rules: two tops and no top", ["Top-cell rules", "Default check order"], "sky130A",
        "GDS with two top cells (`alpha`, `beta` over `leaf`); GDS with no structure",
        "item 1 result and listed names; later items `not-run`",
        "mpw_precheck `check_top_cells` and wafer.space `check_top.py` (top count), tt `boundary_check` "
        "(\"GDS top level not unique\"), each in KLayout 0.30.0's Python (`signoff-ref`).",
        "the verdicts and listed top names of the references; the item results of `oracle.json`.",
        files, [signoff_run("two-tops", "two_tops.gds", "generic-sky130"),
                signoff_run("no-top", "no_top.gds", "generic-sky130")], ref, oracle,
        derivation="""`two_tops.gds` has three structures; `leaf` is referenced by `alpha` and `beta`, which nobody
references, so the tops are `{alpha, beta}` (Requirement "Top-cell rules": a top is a structure no other
structure references). `no_top.gds` has no structure at all, so the top set is empty. Both runs fail item 1
(`top-cell`), listing the names (none for `no_top.gds`). Item 1 is one of items 1-3, so every later item is
`not-run` with "not run: top-cell failed" (Requirement "Default check order", design D4), the run is not
`ready` and `hefesto-cli --signoff` exits 1 (Q-TAPEOUT-67).""")


def case02() -> Case:
    files = {"tt_um_alice_counter.gds": gds(*tile("counter", rect(SKY["met1"], 10000, 10000, 11000, 11000)))}
    ref = [tt_check("tt-klayout_checks", "klayout_checks", "{input}/tt_um_alice_counter.gds", "tt_um_alice_counter",
                    "sky130A"),
           ws_script("ws-check_top", "scripts/klayout/check_top.py", "{input}/tt_um_alice_counter.gds", "--top",
                     "tt_um_alice_counter")]
    oracle = [{"name": "tt", "exit_code": 1, "ready": False,
               "items": [item("top-cell", "pass"),
                         item("top-name", "fail", messages=["expected tt_um_alice_counter, got counter"])],
               "rest": {"result": "not-run", "messages": ["not run: top-name failed"]}}]
    return Case(
        2, "Top-cell name for Tiny Tapeout", ["Top-cell rules"], "sky130A",
        "TT profile; file `tt_um_alice_counter.gds` whose top is `counter`",
        "top-name message", "tt `klayout_checks` (\"Top macro name mismatch\"), wafer.space `check_top.py --top`.",
        "the references' verdict and message; the item result and spec message of `oracle.json`.",
        files, [signoff_run("tt", "tt_um_alice_counter.gds", "tinytapeout-sky130A")], ref, oracle,
        derivation="""The Tiny Tapeout profile requires the top to equal the file stem (`tt_um_alice_counter`); the
only top is `counter`, so `top-name` fails with the spec's text `expected tt_um_alice_counter, got counter`
(Requirement "Top-cell rules", scenario "Wrong top name for Tiny Tapeout"). `top-cell` passes (one top).
`top-name` is item 2, so every later item is `not-run` ("Default check order").""")


def case03() -> Case:
    illegal = gds(cell("a#b", rect(SKY["met1"], 0, 0, 1000, 1000)), cell("top/inv", rect(SKY["met1"], 0, 0, 500, 500)),
                  cell("cn_top", g.sref("a#b", (0, 0)), g.sref("top/inv", (5000, 0))))
    dup = gds(cell("dup", rect(SKY["met1"], 0, 0, 1000, 1000)), cell("dup", rect(SKY["met1"], 0, 0, 2000, 2000)),
              cell("dup_top", g.sref("dup", (0, 0))))
    files = {"illegal.gds": illegal, "duplicate.gds": dup}
    ref = [tt_check("tt-cell_name_check-illegal", "cell_name_check", "{input}/illegal.gds"),
           tt_check("tt-cell_name_check-duplicate", "cell_name_check", "{input}/duplicate.gds"),
           mpw_check("mpw-illegal_cellname-illegal", "checks/illegal_cellname_check/illegal_cellname.py",
                     "run_illegal_cellname_check", "{input}/illegal.gds")]
    oracle = [{"name": "illegal", "items": [item("cell-names", "fail", messages=[
                  "Cell name a#b contains invalid character '#'", "Cell name top/inv contains invalid character '/'"],
                  offenders=[{"name": "a#b"}, {"name": "top/inv"}])]},
              {"name": "duplicate", "items": [item("cell-names", "fail", messages=["dup"], offenders=[{"name": "dup"}])]}]
    return Case(
        3, "Cell-name legality and uniqueness", ["Cell-name legality and uniqueness"], "sky130A",
        "structures `a#b`, `top/inv`; a second file with two STRNAME records `dup`",
        "offender set; spec messages",
        "tt `cell_name_check`, mpw_precheck `run_illegal_cellname_check` (`illegal_cellname.py`).",
        "the references' verdicts and named cells; the offender sets and messages of `oracle.json`.",
        files, [signoff_run("illegal", "illegal.gds", "generic-sky130"),
                signoff_run("duplicate", "duplicate.gds", "generic-sky130")], ref, oracle,
        derivation="""`illegal.gds`: `a#b` contains `#` and `top/inv` contains `/`; the item lists every offending name
(the spec's "list every offending name", unlike tt's check, which stops at the first), with the spec's
message text (tt writes `Cell_name ... '/'`; the spec text is `Cell name ...`). `duplicate.gds` has two
STRNAME records `dup`, a uniqueness violation ("SHALL appear in at most one STRNAME record"); neither
reference checks it (tt reads cells into a name-keyed table), so the oracle is hand-derived.""")


def case04() -> Case:
    tt_file = gds(*tile("tt_um_layers", rect(SKY["met1"], 10000, 10000, 11000, 11000),
                        rect(SKY["met1_bad"], 20000, 10000, 21000, 11000), rect(SKY["met5"], 30000, 10000, 33000, 13000)))
    ws_file = ws_chip("ws_metaltop", "1x1", rect(GF["metal1"], 100000, 100000, 101000, 101000),
                      rect(GF["metaltop"], 200000, 200000, 210000, 210000))
    files = {"tt_um_layers.gds": tt_file, "ws_metaltop.gds": ws_file}
    ref = [tt_check("tt-layer_check", "layer_check", "{input}/tt_um_layers.gds", "sky130A"),
           tt_check("tt-klayout_checks", "klayout_checks", "{input}/tt_um_layers.gds", "tt_um_layers", "sky130A"),
           ws_script("ws-check_size", "scripts/klayout/check_size.py", "{input}/ws_metaltop.gds", "--slot", "1x1")]
    oracle = [{"name": "tt", "items": [item("layers", "fail", messages=["(68, 99)", "met5"],
                                            offenders=[{"layer": [68, 99]}, {"layer": [72, 20], "forbidden": True}])]},
              {"name": "ws", "items": [item("layers", "fail", messages=["MetalTop"],
                                            offenders=[{"layer": [53, 0], "forbidden": True}])]}]
    return Case(
        4, "Layer-map sanity and forbidden layers", ["Layer-map sanity"], "sky130A",
        "S: 68/99 and met5 (72/20) on a TT tile; G: MetalTop (53/0) on a wafer.space chip",
        "listed pairs; forbidden-layer messages",
        "tt `layer_check` and `klayout_checks` (forbidden layers) with sky130A.lyp; wafer.space `check_size.py`.",
        "the references' verdicts and pair lists; the pair lists of `oracle.json`.",
        files, [signoff_run("tt", "tt_um_layers.gds", "tinytapeout-sky130A"),
                signoff_run("ws", "ws_metaltop.gds", "waferspace-gf180mcu", overrides={"slot": "1x1"})], ref, oracle,
        derivation="""sky130A.lyp at the pin lists 68/20 (met1.drawing), 72/20 (met5.drawing) and 235/4
(prBoundary.boundary) but not 68/99, so `(68, 99)` is listed as invalid (scenario "Unknown datatype"); met5 is
valid in the .lyp but forbidden for Tiny Tapeout sky130 (`met5.*`), a separate failure. On wafer.space,
MetalTop 53/0 is above Metal5 and forbidden ("Layer-map sanity" examples).""")


def case05() -> Case:
    met = rect(SKY["met1"], 10000, 10000, 11000, 11000)
    outside = gds(*tile("tt_um_tile_outside", met, rect(SKY["met1"], 150000, 50000, 161200, 51000)))
    corners = [rect(SKY["met1"], 0, 0, 1000, 1000), rect(SKY["met1"], TT_DIE[0] - 1000, TT_DIE[1] - 1000, *TT_DIE)]
    no_boundary = gds(*tile("tt_um_tile_noboundary", *corners, boundary=False))
    correct = gds(*tile("tt_um_tile_ok", met))
    files = {"tt_um_tile_outside.gds": outside, "tt_um_tile_noboundary.gds": no_boundary,
             "tt_um_tile_ok.gds": correct, "template.def": template_def().encode()}
    ref = [tt_check(f"tt-boundary_check-{stem}", "boundary_check", f"{{input}}/tt_um_tile_{stem}.gds",
                    "{input}/template.def", "sky130A") for stem in ("outside", "noboundary", "ok")]
    oracle = [{"name": "outside", "items": [item("boundary", "fail", messages=["Shapes outside project area"])]},
              {"name": "noboundary", "items": [item("boundary", "fail")]},
              {"name": "ok", "items": [item("boundary", "pass")]}]
    runs = [signoff_run(stem, f"tt_um_tile_{stem}.gds", "tinytapeout-sky130A", overrides={"tiles": "1x1"})
            for stem in ("outside", "noboundary", "ok")]
    return Case(
        5, "Boundary and size of a Tiny Tapeout tile", ["Boundary and size"], "sky130A",
        "TT sky130 1x1 tile: met1 reaching x = 161.20 um; no prBoundary; correct tile",
        "messages", "tt `boundary_check` with a Hefesto-authored 1x1 template DEF (die 161.00 x 111.52 um).",
        "the references' verdicts and messages; the item results of `oracle.json`.",
        files, runs, ref, oracle,
        derivation="""Die 161000 x 111520 nm. `outside`: a met1 shape reaches x = 161200 > 161000, so the box differs and
an edge lies outside: "Shapes outside project area". `noboundary`: met1 squares at two corners make the box
exactly the die, but no prBoundary (235/4) rectangle equals it, so the boundary-layer rule fails. `ok`: the
prBoundary rectangle is the die and nothing lies outside: pass.""")


def case06() -> Case:
    files = {}
    for slot in WS_SLOTS:
        files[f"ws_{slot}.gds"] = ws_chip(f"ws_{slot}", slot, rect(GF["metal1"], 100000, 100000, 101000, 101000))
    ref = [ws_script(f"ws-check_size-{slot}", "scripts/klayout/check_size.py", f"{{input}}/ws_{slot}.gds", "--slot", slot)
           for slot in WS_SLOTS]
    ref.append(ws_script("ws-check_size-1x1-as-0p5x1", "scripts/klayout/check_size.py", "{input}/ws_1x1.gds",
                         "--slot", "0p5x1"))
    runs = [signoff_run(slot, f"ws_{slot}.gds", "waferspace-gf180mcu", overrides={"slot": slot}) for slot in WS_SLOTS]
    runs.append(signoff_run("1x1-as-0p5x1", "ws_1x1.gds", "waferspace-gf180mcu", overrides={"slot": "0p5x1"}))
    oracle = [{"name": slot, "items": [item("boundary", "pass")]} for slot in WS_SLOTS]
    oracle.append({"name": "1x1-as-0p5x1", "items": [item("boundary", "fail")]})
    table = "\n".join(f"| `{slot}` | {d} | {waferspace_slot(slot)[0] / 1000:g} | {waferspace_slot(slot)[1] / 1000:g} |"
                      for slot, d in WS_SLOTS.items())
    return Case(
        6, "wafer.space slot sizes", ["Boundary and size"], "gf180mcuD",
        "wafer.space chips of the four slot sizes; the 1x1 chip checked as 0p5x1", "required width and height",
        "wafer.space `check_size.py --slot <slot>` in KLayout 0.30.0's Python.",
        "the references' verdicts and printed sizes; the item results of `oracle.json`.",
        files, runs, ref, oracle,
        derivation=f"""User die (3880 + 2*26) x (5070 + 2*26) = 3932 x 5122 um; slot = (die - (div - 1) * 60) / div
(Requirement "Boundary and size"):

| slot | (div_x, div_y) | width um | height um |
|---|---|---|---|
{table}

Each chip is drawn at exactly its slot size (PR_bndry 0/0 over the die, the 167/5 frame inside it), so each
run passes; the 1x1 chip checked as `0p5x1` (1936 x 5122 um required) fails.""")


def case07() -> Case:
    zero_boundary = g.boundary(*SKY["met1"], [(0, 0), (1000, 0), (2000, 0), (0, 0)], close=False)
    zero_box = g.box(SKY["met1"][0], 0, [(3000, 0), (3000, 0), (3000, 1000), (3000, 1000), (3000, 0)])
    degenerate = g.path(*SKY["met1"], 140, [(5000, 0), (5000, 0)])
    off_grid = rect(SKY["met1"], 1002, 2000, 2000, 3000)
    vendor = cell("vendor_cell", zero_boundary, zero_box, degenerate, off_grid,
                  rect(SKY["met1"], 6000, 0, 7000, 1000))
    files = {"vendor.gds": gds(vendor, cell("vendor_top", g.sref("vendor_cell", (0, 0))))}
    ref = [mpw_check("mpw-zeroarea", "checks/drc_checks/klayout/klayout_gds_drc_check.py", "klayout_gds_drc_check",
                     "zeroarea", {"path": "{mpw_precheck}/checks/drc_checks/klayout/zeroarea.rb.drc"},
                     {"path": "{input}/vendor.gds"}, {"path": "{out}"},
                     keep=(keep("outputs/reports/zeroarea_check.xml", "vendor.zeroarea.lyrdb", "lyrdb"),))
           | {"mkdirs": ["outputs/reports", "logs"]},
           tt_check("tt-klayout_zero_area", "klayout_zero_area", "{input}/vendor.gds",
                    keep=(keep("drc_zero_area.xml", "vendor.tt_zero_area.lyrdb", "lyrdb"),))]
    oracle = [{"name": "vendor", "items": [
        item("zero-area", "fail", offenders=[
            {"cell": "vendor_cell", "layer": [68, 20], "kind": "boundary"},
            {"cell": "vendor_cell", "layer": [68, 20], "kind": "box"},
            {"cell": "vendor_cell", "layer": [68, 20], "kind": "path", "points": [[5000, 0], [5000, 0]]}]),
        item("off-grid", "fail", offenders=[
            {"cell": "vendor_cell", "layer": [68, 20], "point": [1002, 2000]},
            {"cell": "vendor_cell", "layer": [68, 20], "point": [1002, 3000]}])]}]
    return Case(
        7, "Zero-area and off-grid geometry", ["Zero-area and off-grid geometry", "Sign-off run isolation and execution"],
        "sky130A", "vendor cell with a zero-area BOUNDARY, a zero-area BOX, a two-point path of equal points and "
        "an off-grid vertex (x = 1.002 um)", "offenders listed",
        "mpw_precheck `zeroarea.rb.drc` through its `klayout_gds_drc_check` (KLayout 0.30.0), tt "
        "`klayout_zero_area`; hand oracle for off-grid (no reference checks the grid on records).",
        "the references' marker lists (zero area); the offender sets of `oracle.json` (zero area and off-grid).",
        files, [signoff_run("vendor", "vendor.gds", "generic-sky130")], ref, oracle,
        derivation="""All in `vendor_cell` on met1 68/20, in nm. Zero area: the BOUNDARY (0,0) (1000,0) (2000,0)
(0,0) is collinear; the BOX's points span x = 3000 only; the PATH has two equal points (5000,0)
(Requirement "Zero-area and off-grid geometry"; the GDS reader drops such a path, so it is seen on the
records, scenario "Degenerate path seen on records"). Off-grid (5 nm grid, Q-TAPEOUT-60): of the rectangle
(1002,2000)-(2000,3000), x = 1002 is not a multiple of 5, so the vertices (1002,2000) and (1002,3000) are
off grid; every other coordinate in the file is a multiple of 5 (the zero-area elements are on grid). The
rectangle (6000,0)-(7000,1000) is a clean shape.""")


def pins_gds() -> bytes:
    shapes = [rect(SKY["met4_pin"], x - 150, y - 500, x + 150, y + 500) for name, x, y in TEMPLATE_PINS
              if name not in ("uo_out[0]", "ui_in[0]")]
    shapes.append(rect(SKY["met4_pin"], 140000 - 150 + 1000, 110520, 140000 + 150 + 1000, 111520))
    for x1, y1, x2, y2 in POWER_RECTS.values():
        shapes += [rect(SKY["met4"], x1, y1, x2, y2), rect(SKY["met4_pin"], x1, y1, x2, y2)]
    return gds(*tile("tt_um_pins", *shapes))


def case08() -> Case:
    files = {"tt_um_pins.gds": pins_gds(), "tt_um_pins.lef": pins_lef().encode(), "tt_um_pins.v": PINS_VERILOG.encode(),
             "template.def": template_def().encode()}
    ref = [tt_check("tt-pin_check", "pin_check", "{input}/tt_um_pins.gds", "{input}/tt_um_pins.lef",
                    "{input}/template.def", "tt_um_pins", False, "sky130A", module="precheck/pin_check.py"),
           tt_check("tt-power_pin_check", "power_pin_check", "{input}/tt_um_pins.v", "{input}/tt_um_pins.lef", False)]
    run = signoff_run("tt", "tt_um_pins.gds", "tinytapeout-sky130A", "-lef", "{input}/tt_um_pins.lef",
                      "-verilog", "{input}/tt_um_pins.v", overrides={"pin_template": "input/template.def"})
    oracle = [{"name": "tt", "items": [
        item("pins", "fail", messages=["uo_out[0]", "ui_in[0]"]),
        item("power-pins", "fail", messages=["VGND does not have a corresponding 'USE GROUND ;'"])]}]
    return Case(
        8, "Pin and power-pin checks against a TT template", ["Pin and power-pin checks", "Results from other capabilities"],
        "sky130A", "TT template DEF and LEF: missing pin `uo_out[0]`, `ui_in[0]` moved 1 um, `VGND` without `USE GROUND`",
        "messages", "tt `pin_check` (`pin_check.py`) and `power_pin_check` on a Hefesto-authored template DEF.",
        "the references' verdicts and logged errors; the item results and messages of `oracle.json`.",
        files, [run], ref, oracle,
        derivation="""The template has `clk`, `ena`, `ui_in[0]` and `uo_out[0]` on met4. The LEF omits `uo_out[0]` (a
template pin missing) and places `ui_in[0]` 1000 nm to the right (a different rectangle), so `pins` fails
naming both. `PIN VGND` has no `USE GROUND ;`, so `power-pins` fails with the spec's text (scenario
"Missing USE GROUND"). The pin template comes from the profile (Q-TAPEOUT-69), here the case's override of
`pin_template`; LEF and Verilog come from the request.""")


def drc_tile(top: str, errors: int) -> bytes:
    shapes = [rect(SKY["met1"], 10000, 10000, 11000, 11000)]
    shapes += [rect(SKY["met1"], 20000 + 10000 * k, 20000, 20100 + 10000 * k, 22000) for k in range(errors)]
    return gds(*tile(top, *shapes))


def case09() -> Case:
    files = {"tt_um_drc_clean.gds": drc_tile("tt_um_drc_clean", 0), "tt_um_drc_errors.gds": drc_tile("tt_um_drc_errors", 3)}
    ref = [tt_check(f"tt-magic_drc-{top}", "magic_drc", f"{{input}}/{top}.gds", top,
                    keep=(keep("magic_drc.txt", f"{top}.magic_drc.txt"),)) for top in ("tt_um_drc_clean", "tt_um_drc_errors")]
    oracle = [{"name": "clean", "items": [item("magic-drc", "pass", messages=["[INFO]: COUNT: 0"])]},
              {"name": "errors", "items": [item("magic-drc", "fail")]}]
    return Case(
        9, "Magic DRC report on sky130A tiles", ["Magic DRC sign-off run"], "sky130A",
        "S: tt `magic_drc.tcl` on a clean tile and on a tile with 3 known errors (met1 0.10 um wide)",
        "report file text (COUNT, coordinates `%.3f`)",
        "Magic 8.3.694 running tt's `magic_drc.tcl` unmodified, through tt's `magic_drc` function, with the "
        "pinned sky130A `.magicrc`.",
        "Hefesto's Magic DRC text report against `expected/<top>.magic_drc.txt` byte for byte; the item results "
        "of `oracle.json`.",
        files, [signoff_run("clean", "tt_um_drc_clean.gds", "generic-sky130"),
                signoff_run("errors", "tt_um_drc_errors.gds", "generic-sky130")], ref, oracle,
        derivation="""The clean tile has one 1 x 1 um met1 square (width and area above met1.1 0.14 um and met1.6
0.083 um2): `[INFO]: COUNT: 0` and pass (scenario "Clean sky130 tile"). The error tile adds three met1
rectangles 0.10 um wide, 10 um apart: each violates met1.1, so the item fails; the rectangles Magic reports
for them (and so the COUNT) are the reference's.""",
        notes="Captured: Magic 8.3.694 reports `[INFO]: COUNT: 2` for the three straps (two met1.1 rectangles, at "
              "x = 20.100 and 30.100 um; none for the strap at x = 40 um). Hefesto's report must reproduce that.")


def case10() -> Case:
    errors = [rect(GF["metal1"], 100000 + 10000 * k, 100000, 100200 + 10000 * k, 102000) for k in range(3)]
    files = {"ws_magic_errors.gds": ws_chip("ws_magic_errors", "0p5x0p5", *errors)}
    ref = [tt_check("tt-magic_drc-gf180mcuD", "magic_drc", "{input}/ws_magic_errors.gds", "ws_magic_errors",
                    pdk="gf180mcuD", keep=(keep("magic_drc.txt", "ws_magic_errors.magic_drc.txt"),)),
           tt_check("tt-klayout_gf180mcuD_drc", "klayout_gf180mcuD_drc", "{input}/ws_magic_errors.gds", "ws_magic_errors",
                    pdk="gf180mcuD"),
           {"name": "deck-gf180mcu-flat", "kind": "deck",
            "deck": "{pdk_root}/gf180mcuD/libs.tech/klayout/tech/drc/gf180mcu.drc",
            "rd": {"input": "{input}/ws_magic_errors.gds", "report": "{out}/gf180mcu_drc.lyrdb",
                   "topcell": "ws_magic_errors", "variant": "gf180mcuD", "run_mode": "flat", "threads": "1",
                   "decks": "all,-density,-antenna"},
            "env": {"PDK_ROOT": "{pdk_root}", "PDK": "gf180mcuD"},
            "keep": [keep("gf180mcu_drc.lyrdb", "ws_magic_errors.gf180mcu_drc.lyrdb", "lyrdb")]}]
    oracle = [{"name": "ws", "items": [item("magic-drc", "warning", severity="warning")]}]
    return Case(
        10, "Magic DRC non-gating on wafer.space", ["Magic DRC sign-off run", "Position on KLayout DRC decks"],
        "gf180mcuD", "G (wafer.space 0p5x0p5): three Metal1 shapes 0.20 um wide", "item severities; ready state",
        "KLayout 0.30.0 running the pinned `gf180mcu.drc` with decks `all,-density,-antenna`, and Magic 8.3.694 "
        "running tt's `magic_drc.tcl` with the gf180mcuD `.magicrc`. tt's `klayout_gf180mcuD_drc` runs the deck in "
        "`deep` mode, which stops in KLayout 0.30.0 with \"Heap lost: the DeepShapeStore container no longer "
        "exists in Region::edges\" at rule V1.1 (tt asks for KLayout >= 0.30.8); its failed verdict is kept, and "
        "the same deck run directly with `run_mode=flat` (step `deck-gf180mcu-flat`) stops at rule DN.1 with \"'nets': "
        "No netlist extractor available\" (its connectivity rules need deep mode). Both deck runs are captured as "
        "they end (deterministic, but aborted: the 0-item report is not a deck verdict), so the deck item of this case "
        "has no tool reference in the capture image; its oracle is the hand derivation below.",
        "the Magic DRC item's severity (`oracle.json`); the deck item's result against the captured `.lyrdb`; "
        "`ready` as derived below.",
        files, [signoff_run("ws", "ws_magic_errors.gds", "waferspace-gf180mcu", overrides={"slot": "0p5x0p5"},
                            settings={"signoff.klayout_path": "klayout"})], ref, oracle,
        derivation="""The three Metal1 rectangles are 0.20 um wide, under gf180mcu M1.1 (0.23 um), so Magic reports DRC
errors. wafer.space runs Magic DRC as non-gating, so the item's severity is `warning` and it never blocks
`ready` (scenario "Non-gating for wafer.space"). `ready` is then decided by the gating deck item: it is
`ready` only if the captured `gf180mcu.drc` report has no item (and every other blocking item passes); the
deck may flag the same Metal1 widths, in which case the run is not `ready`. The pinned `gf180mcu.drc` does not
complete in KLayout 0.30.0 (see Reference), so the deck verdict is not captured: replay runs the deck item
through a fake runner and checks only the Magic item's severity and that `ready` follows the deck item. Magic's
own report (`expected/ws_magic_errors.magic_drc.txt`) is a tool reference.""",
        notes="KLayout deck reference missing: the capture image's KLayout 0.30.0 cannot finish the pinned "
              "gf180mcu.drc (deep mode: DeepShapeStore heap lost; flat mode: connectivity rules need deep mode).")


def ihp_chip(top: str, *shapes: bytes) -> bytes:
    return gds(cell(top, rect(IHP["prbnd"], 0, 0, 100000, 100000), *shapes))


def m2b_pairs() -> list[bytes]:
    """Three Metal2 bars 1.0 x 10 um, 0.15 um apart (M2.b: 0.21 um): two spacing violations."""
    return [rect(IHP["metal2"], 10000 + 1150 * k, 10000, 11000 + 1150 * k, 20000) for k in range(3)]


def case11() -> Case:
    files = {"ihp_m2b.gds": ihp_chip("ihp_m2b", *m2b_pairs())}
    ref = [tt_check("tt-klayout_sg13g2", "klayout_sg13g2", "{input}/ihp_m2b.gds", pdk="ihp-sg13g2",
                    keep=(keep("drc_sg13g2.xml", "ihp_m2b.sg13g2_drc.lyrdb", "lyrdb", raw=True),))]
    runs = [signoff_run("desktop", "ihp_m2b.gds", "generic-ihp-sg13g2",
                        settings={"signoff.klayout_path": "klayout", "fake_runner_report": "expected/ihp_m2b.sg13g2_drc.lyrdb"}),
            signoff_run("unsupported", "ihp_m2b.gds", "generic-ihp-sg13g2", settings={"tool_runner": "unsupported"})]
    oracle = [{"name": "desktop", "items": [item("klayout:ihp-sg13g2", "fail", markers=[{"rule": "M2.b"}, {"rule": "M2.b"}])]},
              {"name": "unsupported", "ready": False, "items": [item("klayout:ihp-sg13g2", "not-run")]}]
    return Case(
        11, "IHP deck report import", ["Position on KLayout DRC decks", "KLayout deck invocation and report import"],
        "ihp-sg13g2", "I: three Metal2 bars 0.15 um apart (two M2.b violations); same with no tool runner",
        "imported markers; not-run state",
        "KLayout 0.30.0 running the pinned `ihp-sg13g2.drc` through tt's `klayout_sg13g2`; the `.lyrdb` is kept raw.",
        "replay imports `expected/ihp_m2b.sg13g2_drc.lyrdb` through a fake runner and compares the M2.b markers; "
        "the unsupported runner gives `not-run`.",
        files, runs, ref, oracle,
        derivation="""Metal2 bars at x = 10.00, 11.15 and 12.30 um, 1.0 um wide: gaps of 0.15 um < 0.21 um (M2.b), two
violations, so two `M2.b` markers (scenario "Imported deck report"). Other categories the deck reports on
this small chip (for example density) are in the captured report; the oracle names only the M2.b markers.
With a runner that reports unsupported (iPadOS), the deck item is `not-run` and the run is not `ready`.""")


def ant_sky130() -> bytes:
    s = SKY
    shapes = [rect(s["diff"], 0, 0, 1000, 420), rect(s["nsdm"], -125, -125, 1125, 545),
              rect(s["poly"], 425, -130, 575, 1200), rect(s["poly"], 300, 1200, 700, 1600),
              rect(s["npc"], 200, 1100, 800, 1700), rect(s["licon"], 415, 1315, 585, 1485),
              rect(s["li1"], 330, 1230, 670, 1570), rect(s["mcon"], 415, 1315, 585, 1485),
              rect(s["met1"], 300, 1200, 2300, 401200)]
    return gds(cell("ant_sky130", *shapes))


def ant_gf180() -> bytes:
    s = GF
    shapes = [rect(s["comp"], 0, 0, 1000, 600), rect(s["nplus"], -200, -200, 1200, 800),
              rect(s["poly2"], 350, -300, 650, 1800), rect(s["poly2"], 250, 1800, 850, 2400),
              rect(s["contact"], 440, 1990, 660, 2210), rect(s["metal1"], 250, 1800, 2550, 401800)]
    return gds(cell("ant_gf180", *shapes))


def magic_step(name: str, pdk: str, script: str, keep_files: tuple) -> dict:
    return {"name": name, "kind": "magic", "rcfile": f"{{pdk_root}}/{pdk}/libs.tech/magic/{pdk}.magicrc",
            "script": script, "env": {"PDK_ROOT": "{pdk_root}", "PDK": pdk}, "keep": list(keep_files)}


def case12() -> Case:
    files = {"ant_sky130.gds": ant_sky130(), "ant_gf180.gds": ant_gf180(),
             "antenna_sky130.tcl": antenna_tcl("ant_sky130").encode(), "antenna_gf180.tcl": antenna_tcl("ant_gf180").encode()}
    ref = [magic_step("magic-antennacheck-sky130", "sky130A", "{input}/antenna_sky130.tcl",
                      (keep("ant_sky130.feedback.tcl", "ant_sky130.antenna.txt"),)),
           magic_step("magic-antennacheck-gf180", "gf180mcuD", "{input}/antenna_gf180.tcl",
                      (keep("ant_gf180.feedback.tcl", "ant_gf180.antenna.txt"),))]
    oracle = [{"name": "sky130", "items": [item("antenna", "fail", severity="blocking")]},
              {"name": "gf180", "items": [item("antenna", "warning", severity="warning"),
                                          item("klayout:gf180mcu-antenna", "not-run")]}]
    return Case(
        12, "Antenna item: sky130 gating, gf180 advisory", ["Antenna check item"], "sky130A",
        "S: an nfet gate on a 2 x 400 um met1 antenna; G: the same on gf180mcuD", "item results and violation list",
        "Magic 8.3.694 `extract all` then `antennacheck` with each PDK's `.magicrc`; the feedback list is saved.",
        "the violation list (`expected/*.antenna.txt`, Magic's feedback boxes and texts) against Hefesto's "
        "antenna markers; the item results and severities of `oracle.json`.",
        files, [signoff_run("sky130", "ant_sky130.gds", "generic-sky130"),
                signoff_run("gf180", "ant_gf180.gds", "generic-gf180mcu")], ref, oracle,
        derivation="""sky130: the gate is 0.15 x 0.42 um (0.063 um2); its only connection is a met1 plate of 2 x 400 um
(800 um2, about 800 um2 of sidewall at 0.35 um thickness), with no diffusion on the net, far above the
sky130 met1 ratio limits of the tech file, so `antenna` fails and is gating on sky130. gf180mcuD: the same
construction; Magic antenna checking is advisory there, so the item is `warning`, and the KLayout antenna
item is `not-run` without `klayout` (scenario "Advisory antenna on gf180"). The violation list itself is the
reference's.""")


def case13() -> Case:
    width, height = waferspace_slot("0p5x0p5")
    fill = cell("ws_chip_fill", rect(GF["metal1"], 500000, 500000, 501000, 501000))
    chip = gds(fill, cell("ws_chip", rect(GF["pr_bndry"], 0, 0, width, height), g.sref("ws_chip_fill", (0, 0))))
    files = {"ws_chip.gds": chip}
    oracle = [{"name": "ws", "ready": False, "items": [
        item("fill", "warning", messages=["freshness"]),
        item("seal-ring", "fail", messages=["seal ring"])]}]
    return Case(
        13, "Fill freshness and missing seal ring", ["Density, fill and seal ring items", "Results from other capabilities"],
        "gf180mcuD", "G (wafer.space): fill cell `ws_chip_fill` instanced, no 167/5 and no seal ring cell",
        "item results", "hand oracle.", "the item results of `oracle.json`.",
        files, [signoff_run("ws", "ws_chip.gds", "waferspace-gf180mcu", overrides={"slot": "0p5x0p5"})], [], oracle,
        derivation="""No fill or seal ring provider is registered in this run (Q-TAPEOUT-64 fallbacks). Fill presence is
read from the records: the top `ws_chip` instances `ws_chip_fill` (`<top>_fill`), so fill is present, and
its freshness is unknown: `warning` (Requirement "Results from other capabilities"). The seal ring: no shape
on 167/5 anywhere in the hierarchy and no recipe top cell (`advSeal_6um_gen`, `sealring_complete`) or profile
cell, so the seal ring item fails with a message that the program requires a seal ring (scenario
"wafer.space without seal ring"); the run is not `ready`.""")


def case14() -> Case:
    files = {"schematic.spice": SCHEMATIC.encode(), "layout.spice": LAYOUT_NETLIST.encode(), "lvs.tcl": LVS_TCL.encode()}
    ref = [{"name": "netgen-lvs", "kind": "netgen", "argv": ["source", "input/lvs.tcl"], "env": {"PDK_ROOT": "{pdk_root}"},
            "keep": [keep("comp.out", "buf.comp.out"), keep("comp.json", "buf.comp.json")]}]
    oracle = [{"name": "lvs", "items": [item("lvs", "fail", evidence=["lvs"])]}]
    run = signoff_run("lvs", "layout.spice", "generic-sky130", "-netlist", "{input}/schematic.spice")
    run["note"] = ("The LVS provider's input is the layout netlist; until the sign-off session extracts a layout "
                   "for this case (R2 PROVIDERS), replay feeds layout.spice as the extracted netlist.")
    return Case(
        14, "LVS item with one missing net", ["LVS item", "Results from other capabilities"], "sky130A",
        "LVS of a two-stage buffer whose layout netlist merges net `mid` into `Y`", "item result and report link",
        "netgen (M9 capture tooling, the `lvs_cases.py` pattern) running `lvs ... -json` with the pinned "
        "`sky130A_setup.tcl`.",
        "the netgen verdict (`expected/buf.comp.out`, `buf.comp.json`, `lvs-canonical`) against the LVS item's "
        "result and its linked report.",
        files, [run], ref, oracle,
        derivation="""The reference netlist has nets A, Y, mid, VPWR, VGND; the layout netlist merges `mid` into `Y`,
one net fewer (scenario "LVS mismatch"), so the comparison is not a unique match: the item fails and links
the LVS report (evidence under its item folder).""")


def case15() -> Case:
    base = [rect(SKY["met1"], 10000, 10000, 11000, 11000)]
    first = gds(*tile("tt_um_waive", *base, rect(SKY["met1"], 20000, 20000, 20100, 22000)))
    moved = gds(*tile("tt_um_waive", *base, rect(SKY["met1"], 20005, 20000, 20105, 22000)))
    files = {"waive_a/tt_um_waive.gds": first, "waive_b/tt_um_waive.gds": moved}
    steps = [["signoff", "waive", "magic-drc", "-marker", "1", "-reason", "accepted narrow strap"],
             {"run": "moved"},
             ["signoff", "waive", "boundary", "-reason", "boundary checked by hand"]]
    runs = [signoff_run("first", "waive_a/tt_um_waive.gds", "generic-sky130", steps=steps),
            signoff_run("moved", "waive_b/tt_um_waive.gds", "generic-sky130"),
            signoff_run("tt", "waive_a/tt_um_waive.gds", "tinytapeout-sky130A",
                        steps=[["signoff", "waive", "boundary", "-reason", "boundary checked by hand"]])]
    oracle = [{"name": "first", "items": [item("magic-drc", "waived")]},
              {"name": "moved", "items": [item("magic-drc", "fail", waivers=[{"state": "lapsed"}])]},
              {"name": "tt", "waive": {"item": "boundary", "refused": True, "messages": ["precheck"]}}]
    return Case(
        15, "Waivers: lapse and refusal", ["Waivers", "Waiver store"], "sky130A",
        "waive a DRC marker, move its geometry by 5 nm; try to waive a TT boundary item", "waiver lapse; refusal",
        "hand oracle.", "the waiver states and item results of `oracle.json`.",
        files, runs, [], oracle,
        derivation="""Run `first` has one Magic DRC marker (the 0.10 um met1 strap); waiving it as marker 1 makes the item
`waived` (generic profiles accept waivers on every item). The `moved` file shifts the strap by 5 nm in x: the
waiver's geometry no longer equals the marker, so it lapses, stays in `waivers.json`, is shown as lapsed and
the marker counts as a failure (scenario "Marker moved by one grid unit"). With the Tiny Tapeout profile, the
boundary item is enforced by the program's precheck, so `signoff waive boundary` is refused with that
explanation (scenario "Unwaivable precheck item"); the profile's waivable flags decide it.""")


def case16() -> Case:
    files = {"headless_top.gds": gds(*tile("headless_top", rect(SKY["met1"], 10000, 10000, 11000, 11000)))}
    runs = [signoff_run("headless", "headless_top.gds", "generic-sky130"),
            signoff_run("bad-profile", "headless_top.gds", "no-such-profile")]
    oracle = [{"name": "headless", "exit_code": 1, "ready": False,
               "reports": ["results.json", "results.md", "results.xml"],
               "junit": {"testcase_per_item": True, "not-run": "skipped", "not-applicable": "skipped",
                         "fail-blocking": "error", "warning": "system-out", "waived": "property"},
               "items": [item("magic-drc", "pass")]},
              {"name": "bad-profile", "exit_code": 2, "run_folder": False}]
    return Case(
        16, "Headless run reports and exit codes", ["Sign-off reports", "Checklist model", "Run folders and report details",
                                                     "Sign-off command and headless mode"], "sky130A",
        "headless run without `klayout`; the same with an unknown profile", "`results.json`, `results.md`, "
        "`results.xml`; exit code", "hand oracle.",
        "`results.json` with `timing` removed (`signoff-results`), the JUnit mapping and the exit codes of "
        "`oracle.json`.",
        files, runs, [], oracle,
        derivation="""generic-sky130 lists the sky130 KLayout decks as gating; without `klayout` they are `not-run`, so the
run completes but is not `ready`: exit 1 (Q-TAPEOUT-67). `results.xml` has one `testcase` per item; `not-run`
and `not-applicable` items are `skipped`, a blocking `fail` an `error`, a `warning` a `system-out`, `waived` a
passing case with a property (Q-TAPEOUT-66). The DRC-clean tile passes Magic DRC. With `--profile
no-such-profile` the CLI prints the error and exits 2 without creating a run folder (scenario "Unknown
profile"). Two runs on the same input give byte-identical `results.json` once `timing` is removed
(scenario "Deterministic reports").""")


def case17() -> Case:
    narrow = [rect(SKY["met1"], 800000 + 10000 * k, 20000, 800100 + 10000 * k, 22000) for k in range(3)]
    dense = gds(cell("dens_drc", rect(SKY["met1"], 0, 0, 700000, 700000), *narrow))
    files = {"tt_um_carol_x.gds": gds(*tile("carol_x", rect(SKY["met1"], 10000, 10000, 11000, 11000))),
             "dens_drc.gds": dense}
    oracle = [{"name": "stop", "items": [item("top-cell", "pass"), item("top-name", "fail")],
               "rest": {"result": "not-run", "messages": ["not run: top-name failed"]}},
              {"name": "continue", "items": [item("magic-drc", "fail"), item("density", "fail")]}]
    runs = [signoff_run("stop", "tt_um_carol_x.gds", "tinytapeout-sky130A"),
            signoff_run("continue", "dens_drc.gds", "generic-sky130", settings={"signoff.klayout_path": "",
                                                                               "providers": ["density"]})]
    return Case(
        17, "Stop rule and continue after failure", ["Default check order", "Checklist model"], "sky130A",
        "blocking failure in item 2; Magic DRC and density failing in one run", "`not-run` chain; both failures",
        "hand oracle.", "the item results of `oracle.json`.", files, runs, [], oracle,
        derivation="""`stop`: the TT profile needs top `tt_um_carol_x` (the file stem), the top is `carol_x`: item 2 fails
and every item from 3 on is `not-run` (stop rule for items 1-3). `continue`: a 700 x 700 um solid met1 plate
(100 % metal in every density window, over the sky130 met1 maximum) and three 0.10 um met1 straps (met1.1):
with a density provider registered, both the DRC and the density items fail in the same run (scenario
"Continue after DRC failure"); without one, density is `not-run` (scenario "Density provider missing").""")


def case18() -> Case:
    a = gds(*tile("stale_top", rect(SKY["met1"], 10000, 10000, 11000, 11000)))
    b = gds(*tile("stale_top", rect(SKY["met1"], 10000, 10000, 11000, 11000), rect(SKY["met1"], 20000, 10000, 21000, 11000)))
    n2 = SCHEMATIC.replace("w=0.84", "w=1.68")
    files = {"a/stale_top.gds": a, "b/stale_top.gds": b, "n1.spice": SCHEMATIC.encode(), "n2.spice": n2.encode()}
    run = signoff_run("base", "a/stale_top.gds", "generic-sky130", "-netlist", "{input}/n1.spice")
    run["changes"] = [{"name": "input", "replace": {"input/a/stale_top.gds": "input/b/stale_top.gds"}},
                      {"name": "netlist", "replace": {"input/n1.spice": "input/n2.spice"}},
                      {"name": "waiver", "command": ["signoff", "waive", "lvs", "-reason", "reference netlist under review"]}]
    oracle = [{"name": "base", "staleness": {
        "input": {"*": "stale_run_key"},
        "netlist": {"lvs": "stale_fingerprint", "*": "fresh"},
        "waiver": {"*": "fresh", "ready_reevaluated": True}}}]
    return Case(
        18, "Staleness per item", ["Sign-off input identity and freshness", "Checklist model"], "sky130A",
        "run key change; reference netlist change; waiver change", "stale flags per item", "hand oracle.",
        "the per-item staleness of `oracle.json`.", files, [run], [], oracle,
        derivation="""Q-TAPEOUT-54: replacing the input (`a` by `b`, a different SHA-256) changes the run key, so every item
is `stale_run_key`. Replacing the reference netlist `n1` by `n2` (a pfet width changed) changes only the LVS
item's fingerprint (the netlist's SHA-256): only `lvs` is `stale_fingerprint` and the run is no longer `ready`
(scenario "New reference netlist"). Adding a waiver re-evaluates `ready` without making anything stale.""")


def case19() -> Case:
    top = ihp_chip("chip_top", *m2b_pairs())
    core = ihp_chip("chip_core", *m2b_pairs())
    files = {"attach_top.gds": top, "attach_core.gds": core,
             "sidecar_hash/chip_top.lyrdb.meta.json": json_bytes({"schema": 1, "input_sha256": sha256(top),
                                                                   "input_size": len(top)}),
             "sidecar_size/chip_top.lyrdb.meta.json": json_bytes({"schema": 1, "input_sha256": sha256(core),
                                                                   "input_size": len(top)})}
    ref = [tt_check(f"tt-klayout_sg13g2-{name}", "klayout_sg13g2", f"{{input}}/attach_{name}.gds", pdk="ihp-sg13g2",
                    keep=(keep("drc_sg13g2.xml", f"chip_{name}.lyrdb", "lyrdb", raw=True),)) for name in ("top", "core")]
    steps = [["signoff", "attach", "klayout:ihp-sg13g2", "{work}/sidecar_hash/chip_top.lyrdb"],
             ["signoff", "attach", "klayout:ihp-sg13g2", "{work}/sidecar_size/chip_top.lyrdb"],
             ["signoff", "attach", "klayout:ihp-sg13g2", "{work}/plain/chip_core.lyrdb"]]
    run = signoff_run("attach", "attach_top.gds", "generic-ihp-sg13g2", settings={"tool_runner": "unsupported"},
                      steps=steps)
    run["stage"] = {"{work}/sidecar_hash/chip_top.lyrdb": "expected/chip_top.lyrdb",
                    "{work}/sidecar_hash/chip_top.lyrdb.meta.json": "input/sidecar_hash/chip_top.lyrdb.meta.json",
                    "{work}/sidecar_size/chip_top.lyrdb": "expected/chip_top.lyrdb",
                    "{work}/sidecar_size/chip_top.lyrdb.meta.json": "input/sidecar_size/chip_top.lyrdb.meta.json",
                    "{work}/plain/chip_core.lyrdb": "expected/chip_core.lyrdb"}
    oracle = [{"name": "attach", "attach": [
        {"report": "sidecar_hash/chip_top.lyrdb", "accepted": True, "match": "input hash"},
        {"report": "sidecar_size/chip_top.lyrdb", "accepted": True, "match": "matched by top cell and size"},
        {"report": "plain/chip_core.lyrdb", "accepted": False, "messages": ["chip_core"]}]}]
    return Case(
        19, "Attached deck reports", ["KLayout deck invocation and report import", "Position on KLayout DRC decks"],
        "ihp-sg13g2", "attached `.lyrdb`: sidecar hash; top cell and size; different top", "accept, "
        "\"matched by top cell and size\", refusal",
        "KLayout 0.30.0 running the pinned `ihp-sg13g2.drc` (tt's `klayout_sg13g2`) produces both reports, kept "
        "raw; the attach rule is a hand oracle.",
        "the attach decisions of `oracle.json`, on the captured reports.", files, [run], ref, oracle,
        derivation="""Q-TAPEOUT-62. `sidecar_hash`: the sidecar names the SHA-256 of `attach_top.gds`: accepted by hash.
`sidecar_size`: its sidecar names another file's hash (`attach_core.gds`) but the size of `attach_top.gds`,
and the report's top cell is `chip_top`, the input's top: accepted, marked "matched by top cell and size".
`chip_core.lyrdb` has no sidecar and its top cell is `chip_core` while the input's top is `chip_top`:
refused with the reason, and the deck item stays `not-run` (scenario "Foreign report with a different top
cell").""")


def case20() -> Case:
    shapes = {"Inv": rect(SKY["met1"], 0, 0, 1000, 1000), "inv": rect(SKY["met1"], 0, 0, 2000, 1000),
              "adder": rect(SKY["met1"], 0, 0, 500, 500), "tt_um_bob_x_ok": rect(SKY["met1"], 0, 0, 600, 600),
              "sky130_fd_sc_hd__inv_1": rect(SKY["met1"], 0, 0, 700, 700)}
    cells = [cell(name, shape) for name, shape in shapes.items()]
    refs = [g.sref(name, (5000 * k, 0)) for k, name in enumerate(shapes)]
    files = {"tt_um_bob_x.gds": gds(*cells, *tile("tt_um_bob_x", *refs))}
    ref = [tt_check("tt-cell_name_check", "cell_name_check", "{input}/tt_um_bob_x.gds"),
           mpw_check("mpw-illegal_cellname", "checks/illegal_cellname_check/illegal_cellname.py",
                     "run_illegal_cellname_check", "{input}/tt_um_bob_x.gds")]
    oracle = [{"name": "tt", "items": [item("cell-names", "warning", messages=["Inv", "inv", "adder", "tt_um_bob_x_"],
                                            offenders=[{"name": "Inv"}, {"name": "inv"}, {"name": "adder"}]),
                                       item("renamed-names", "not-applicable",
                                            messages=["file not exported in this session"])]}]
    return Case(
        20, "Case-only collisions, renames and the prefix rule", ["Cell-name legality and uniqueness",
                                                                  "Export-dependent findings"], "sky130A",
        "cells `Inv` and `inv` of different content; user cell `adder` without prefix; a PDK cell",
        "warnings and rename list", "tt `cell_name_check` and mpw_precheck `run_illegal_cellname_check` (both "
        "pass: no `#` or `/`); the prefix and case rules and Hefesto's `gds write` renames are a hand oracle.",
        "the references' verdicts; the warnings of `oracle.json`.",
        files, [signoff_run("tt", "tt_um_bob_x.gds", "tinytapeout-sky130A", overrides={"prefix_rule": True})], ref, oracle,
        derivation="""`Inv` and `inv` differ only in case and differ in content (1.0 vs 2.0 um wide): a warning. With the
prefix rule on, user cells must start with `tt_um_bob_x_`: `adder`, `Inv` and `inv` do not; `tt_um_bob_x_ok`
does; `sky130_fd_sc_hd__inv_1` is a PDK library cell (`libs.ref` name), exempt (scenario "Prefix rule"). The
file was not exported in this session, so the renamed-name finding is `not-applicable` with "file not
exported in this session" (Q-TAPEOUT-59, scenario "Headless run of a foreign file"); the renamed list of a
same-session `gds write` is exercised in replay with a session export.""")


def oas_layout() -> bytes:
    child = [o.cell("fmt_child"), o.rectangle(layer=68, datatype=20, width=1000, height=1000, x=0, y=0)]
    top = [o.cell("fmt_top"), o.placement("fmt_child", x=0, y=0),
           o.rectangle(layer=68, datatype=20, width=998, height=1000, x=1002, y=2000)]
    return o.oasis_file([*child, *top])


def case21() -> Case:
    layout = gds(cell("fmt_child", rect(SKY["met1"], 0, 0, 1000, 1000)),
                 cell("fmt_top", g.sref("fmt_child", (0, 0)), rect(SKY["met1"], 1002, 2000, 2000, 3000)))
    files = {"fmt_top.gds": layout, "fmt_top.gds.gz": gz_stored(layout), "fmt_top.oas": oas_layout()}
    oracle = [{"name": "gds", "input_sha256": sha256(layout), "decompressed_sha256": None,
               "items": [item("off-grid", "fail", offenders=[{"cell": "fmt_top", "point": [1002, 2000]},
                                                             {"cell": "fmt_top", "point": [1002, 3000]}])]},
              {"name": "gds.gz", "input_sha256": sha256(files["fmt_top.gds.gz"]), "decompressed_sha256": sha256(layout),
               "same_items_as": "gds"},
              {"name": "oas", "input_sha256": sha256(files["fmt_top.oas"]), "same_items_as": "gds"}]
    runs = [signoff_run(name, f"fmt_top.{name}", "generic-sky130") for name in ("gds", "gds.gz", "oas")]
    return Case(
        21, "Same layout as .gds, .gds.gz and .oas", ["Sign-off input identity and freshness",
                                                      "Sign-off run isolation and execution"], "sky130A",
        "the same layout as `.gds`, `.gds.gz` and `.oas`", "identical item results; hashes",
        "hand oracle: the `.gds` run.", "the hashes and item results of `oracle.json`; the three runs' items "
        "against each other.", files, runs, [], oracle,
        derivation="""The three files hold the same cells (`fmt_child` with a 1 x 1 um met1 square; `fmt_top` placing it and
a met1 rectangle from x = 1.002 um). The `.gds.gz` is a gzip member of the `.gds` (stored blocks): its input
hash differs and its recorded decompressed hash equals the `.gds` hash (scenario "Compressed input"). The
OASIS file is decoded with Hefesto's codec and checked by the same record-level items, naming offenders
with the OASIS cell names (Q-TAPEOUT-53), so every item result equals the `.gds` run's; off-grid lists the
vertices (1002, 2000) and (1002, 3000) of `fmt_top`.""")


def case22() -> Case:
    files = {"gen_sky130.gds": gds(cell("gen_sky130", rect(SKY["met1"], 0, 0, 1000, 1000))),
             "gen_gf180.gds": gds(cell("gen_gf180", rect(GF["metal1"], 0, 0, 1000, 1000))),
             "gen_ihp.gds": gds(cell("gen_ihp", rect(IHP["metal2"], 0, 0, 1000, 1000)))}
    runs = [signoff_run("sky130", "gen_sky130.gds", "generic-sky130"),
            signoff_run("gf180mcu", "gen_gf180.gds", "generic-gf180mcu"),
            signoff_run("ihp-sg13g2", "gen_ihp.gds", "generic-ihp-sg13g2")]
    oracle = [{"name": "sky130", "ready": False, "exit_code": 1,
               "items": [item("magic-drc", "pass", severity="blocking"), item("seal-ring", "not-applicable"),
                         item("fill", "not-applicable"), item("density", "not-run")],
               "match": {"klayout:*": {"result": "not-run"}}},
              {"name": "gf180mcu", "ready": False, "exit_code": 1,
               "items": [item("magic-drc", "pass", severity="warning"), item("seal-ring", "not-applicable"),
                         item("fill", "not-applicable"), item("density", "not-run")],
               "match": {"klayout:*": {"result": "not-run"}}},
              {"name": "ihp-sg13g2", "ready": False, "exit_code": 1,
               "items": [item("magic-drc", "pass", severity="warning"), item("seal-ring", "not-applicable"),
                         item("fill", "not-applicable"), item("density", "not-run")],
               "match": {"klayout:*": {"result": "not-run"}}}]
    return Case(
        22, "Generic profiles without KLayout", ["Checklist profiles", "Position on KLayout DRC decks"], "sky130A",
        "one small layout per PDK with its generic profile, on desktop without `klayout`", "results and `ready`",
        "hand oracle.", "the item results and `ready` of `oracle.json`.", files, runs, [], oracle,
        derivation="""Requirement "Checklist profiles": a generic profile has the default order, Magic DRC gating on sky130
and `warning` elsewhere, its PDK's KLayout decks as gating items, no seal ring or fill requirement and every
item waivable. Without `klayout` each deck item is `not-run`, so no generic run is `ready` (exit 1, scenario
"No program selected"). Seal ring and fill are not required: `not-applicable`. No density provider:
`not-run`. LVS without a reference netlist is left out of the oracle: the generic-profile text says
`not-applicable`, Requirement "Results from other capabilities" says `not-run` (reported as a proposed
decision row). Each layout is one metal square, DRC-clean.""",
        notes="The LVS result without a reference netlist is not asserted (see the derivation).")


CASES = (case01, case02, case03, case04, case05, case06, case07, case08, case09, case10, case11, case12, case13,
         case14, case15, case16, case17, case18, case19, case20, case21, case22)


def all_cases() -> list[Case]:
    return [build() for build in CASES]


# --- rendering -----------------------------------------------------------------------------------------------

def json_bytes(value) -> bytes:
    return (json.dumps(value, indent=2, ensure_ascii=False) + "\n").encode("utf-8")


def input_manifest(case: Case) -> dict:
    return {f"input/{name}": {"sha256": sha256(data), "size": len(data)} for name, data in sorted(case.files.items())}


def cmd_json(case: Case) -> dict:
    return {"schema": 1, "id": case.id, "capability": CAPABILITY, "requirements": case.requirements,
            "title": case.title, "pdk": PDKS[case.pdk], "inputs": input_manifest(case), "runs": case.runs,
            "reference": case.reference, "oracle": "oracle.json" if case.oracle else None}


def readme(case: Case) -> str:
    inputs = "\n".join(f"- `input/{name}` ({len(data)} bytes, SHA-256 `{sha256(data)[:16]}...`)"
                       for name, data in sorted(case.files.items()))
    steps = "\n".join(f"- `{step['name']}` ({step['kind']})" for step in case.reference) or "- none (hand oracle)"
    pdk = PDKS[case.pdk]
    parts = [f"# {case.id}: {case.title}", "",
             f"Capability `{CAPABILITY}`; requirements: {', '.join(case.requirements)}.", "",
             f"Generated by `tools/golden/authoring/signoff_cases.py` (do not edit by hand). PDK {pdk['variant']} @ "
             f"`{pdk['version']}`.", "", "## Input", "", case.summary + ".", "", inputs, "",
             "## Reference", "", case.reference_text, "", steps, "",
             "Reference outputs are captured only in CI (`golden-capture.yml`, job `signoff-ref`) into `expected/`.",
             "", "## Compared", "", case.compared, ""]
    if case.oracle:
        parts += ["## Hand oracle", "", case.derivation, ""]
    if case.notes:
        parts += ["## Notes", "", case.notes, ""]
    return "\n".join(parts)


def render(case: Case) -> dict[str, bytes]:
    out = {f"input/{name}": data for name, data in case.files.items()}
    out["cmd.json"] = json_bytes(cmd_json(case))
    out["README.md"] = readme(case).encode("utf-8")
    if case.oracle:
        out["oracle.json"] = json_bytes({"schema": 1, "id": case.id, "runs": case.oracle})
    return out


def inventory_row(case: Case) -> str:
    return (f"| {case.id} | {CAPABILITY} | {case.summary} | {case.capture} | "
            f"{'; '.join(case.requirements)} |")


def inventory_text(text: str, cases: list[Case]) -> str:
    """CASES.md with its TAPEOUT-SIGNOFF rows (or the SO-NN rows they replace) rewritten, in place."""
    lines = text.split("\n")
    own = [i for i, line in enumerate(lines) if line.startswith(("| SO-", f"| {PREFIX}"))]
    if not own:
        raise ValueError("CASES.md has no SO- or TAPEOUT-SIGNOFF- rows to replace")
    if own != list(range(own[0], own[-1] + 1)):
        raise ValueError("the sign-off rows of CASES.md are not contiguous")
    return "\n".join(lines[:own[0]] + [inventory_row(c) for c in cases] + lines[own[-1] + 1:])


def write(cases: list[Case], root: Path = GOLDEN, check: bool = False) -> list[Path]:
    """Write every case's generated files under ``root``; return the paths that differed (or would)."""
    stale: list[Path] = []
    for case in cases:
        case_dir = root / case.id
        for rel, data in sorted(render(case).items()):
            path = case_dir / rel
            if path.is_file() and path.read_bytes() == data:
                continue
            stale.append(path)
            if not check:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
    return stale


def write_inventory(cases: list[Case], path: Path = INVENTORY, check: bool = False) -> bool:
    text = path.read_text(encoding="utf-8")
    new = inventory_text(text, cases)
    if new != text and not check:
        path.write_text(new, encoding="utf-8")
    return new != text


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="report stale files, write nothing")
    args = parser.parse_args(argv)
    cases = all_cases()
    stale = write(cases, check=args.check)
    if write_inventory(cases, check=args.check):
        stale.append(INVENTORY)
    for path in stale:
        print(path.relative_to(REPO))
    return 1 if (args.check and stale) else 0


if __name__ == "__main__":
    sys.exit(main())

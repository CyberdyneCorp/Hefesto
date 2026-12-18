#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The DIGITAL golden cases DF-IMP-01..19, DF-RUN-01..17, DF-RES-01..14 and DF-MS-01..14
(openspec/changes/m10-digital-flow design D16, task 6.1).

Writes ``tests/golden/DIGITAL/cases/<ID>/`` for every row of ``tests/golden/DIGITAL/CASES.md``. The capability and
requirements of a case are read from its CASES.md row (checked against the living specs); this script adds the
reference, comparators, round, gate and status of design D16 and, for the round-1 cases, the inputs and the
hand-derived oracles.

Every case has a ``digital.toml``::

    schema = 1
    id = "DF-IMP-02"
    area = "DIGITAL"
    capability = "digital-flow-block-import"
    requirements = ["Import sources"]
    status = "hand-r1"          # see STATUSES
    round = "R1"                # the round of design D1 whose replay checks the case
    gate = ""                   # "G1-MAGIC" | "G1-LL" | "" (none)
    reference = "..."           # design D16's reference column
    comparators = ["digital-json", "file hashes"]   # design D16's comparator column (descriptive)
    replay = "cli"              # cli: tools/golden/digital_replay.py runs its cli steps through hefesto-cli
                                # unit: the core/place unit tests read the oracle (tests/unit/digital/)
                                # capture: case.toml, captured by golden-capture.yml and replayed by replay.py
                                # none: no replay yet (later rounds, live cases)
    requires_commands = ["block"]   # hefesto-cli commands the replay needs; skipped (77) while missing
    note = "..."

    [[outputs]]                 # each compared output (paths relative to the case directory)
    path = "expected/hand/block.json"
    comparator = "digital-json" # a comparator of tools/golden/compare
    masks = []

``status`` is one of:

* ``hand-r1``: round 1; ``input/`` holds small hand-made fixtures (LEF, GDS, DEF, netlists, a LibreLane-style
  ``MACROS`` configuration, projects with stored blocks) and ``expected/hand/oracle.json`` the hand-derived
  oracle (schema below). Its replay needs the ``block`` command of the core workstream (task 2.2); until
  hefesto-cli has it, ``digital_replay.py`` reports the case as skipped (77).
* ``magic-g1``: captured from Magic 8.3.694 or netgen by the regular capture job of ``golden-capture.yml`` (gate
  G1-MAGIC). The directory also has a ``case.toml`` and ``input/commands.tcl`` (or ``input/run.tcl``) written
  through ``authoring/tclcase.py``; ``expected/`` comes from CI only. DF-IMP-16 and -17 read the real ``spm``
  LEF and GDS of the committed fixture (``final/lef/spm.lef``, ``final/gds/spm.gds``), staged as ``[[external]]``
  ``golden`` inputs (re-authored in round 3, after G1-LL); DF-MS-12..14 keep small hand-made inputs.
* ``fixture-g1-ll``: reads a pruned LibreLane run under ``tests/golden/DIGITAL/fixtures/`` written by the
  ``librelane-fixtures`` job (gate G1-LL). Manifest only until that capture PR lands.
* ``fake-r2``: round 2 DF-RUN cases. ``input/`` holds a flow design, a PDK store in the ciel layout and the
  scenario of the fake ``librelane`` (``tools/golden/fake_librelane/``); ``cli`` cases replay through
  ``hefesto-cli --flow-run`` and ``flow`` command lines (``{work}``, ``{fake}`` placeholders, see
  ``digital_replay.py``), ``unit`` cases name the RUN unit test that checks them. The configuration cases
  DF-RUN-02, -03 and -04 skip (77) until the CONFIG commands land.
* ``pending-r2`` / ``pending-r3``: authored in round 2 (fake ``librelane``, task 6.4) or round 3. Manifest only.
* ``live-r4``: the live cases of the ``librelane-fixtures`` job (task 6.5) before they ran. Manifest only.
* ``live``: the live cases DF-RUN-15 and DF-MS-09, run by the ``librelane-fixtures`` job of ``golden-capture.yml``
  (``tools/golden/librelane_fixtures/live.py``; CI only, Linux x86_64). ``expected/live/oracle.json`` lists the
  commands the job runs (``mode`` ``live``), the checks and the green run ids; nothing replays them elsewhere.

``expected/hand/oracle.json``::

    {"schema": 1, "id": "DF-IMP-02", "pdk": {...}, "steps": [step, ...], "facts": {...}}

A step is ``{"name", "mode", "args" | "operation", "expect"}``. ``mode`` ``cli`` steps run
``hefesto-cli <args>`` in a scratch copy of ``input/`` (``{work}`` is that copy; ``--pdk-root`` is added by the
harness); ``unit`` steps describe an operation (``operation``) that a unit test performs. ``expect`` may hold:
``exit`` (status), ``diagnostics`` (list of ``{"code", "contains": [...]}`` that must appear on stdout or stderr),
``absent`` (paths that must not exist), ``files`` (``{path: {"sha256", "bytes"}}``), ``json`` (``{path:
{"expected": <case-relative path>, "comparator": "digital-json", "ignore": [<member path>, ...]}}``) and free-form
``json_subset`` (``{path: value}``: each member the value names must match, arrays element by element with
the same length, so free texts such as check messages are left out) and free-form values for unit steps
(``transform``, ``ports``, ``entries``, ...). ``facts`` lists the hand derivation.
``generated`` in the oracle lists inputs over 64 KiB that the harness writes before the steps (``pad_to``).

Usage (from the repository root; ``-I``: no implicit path entries):

    python3 -I tools/golden/authoring/digital_cases.py            # write the cases
    python3 -I tools/golden/authoring/digital_cases.py --check    # exit 1 if a write would change a file
    python3 -I tools/golden/authoring/digital_cases.py --dispatch # the golden-capture.yml dispatch command
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import gdsgen as g  # noqa: E402
from common import gzip_bytes  # noqa: E402
import tclcase  # noqa: E402
from tclcase import TclCase, p  # noqa: E402

REPO = HERE.parents[2]
AREA = "DIGITAL"
AREA_DIR = REPO / "tests" / "golden" / AREA
CASES_DIR = AREA_DIR / "cases"
CASES_MD = AREA_DIR / "CASES.md"
SPECS = REPO / "openspec" / "specs"
DRIVER = "digital_cases.py"
HEADER = "# SPDX-License-Identifier: Apache-2.0\n# Copyright 2026 The Hefesto Authors\n"

# The project PDK of every hand case: sky130A at the pinned ciel release (scripts/fetch_pdk.py OPEN_PDKS_PIN;
# tests/test_digital_cases.py keeps them equal).
PDK = {"family": "sky130", "variant": "sky130A", "version": "5740c4a81c42f9fe4af5ef2ee258a99151053d28",
       "scl": "sky130_fd_sc_hd"}
GF_PDK = {"name": "gf180mcuD", "version": "5740c4a81c42f9fe4af5ef2ee258a99151053d28"}
UNIT_UM = 0.005  # one sky130A internal unit in microns (magscale 1 2 of a 0.01 µm lambda)
STATUSES = ("hand-r1", "magic-g1", "fixture-g1-ll", "fake-r2", "pending-r2", "pending-r3", "live-r4", "live")
REPLAYS = ("cli", "unit", "capture", "none")
CLI = ["--no-log", "--diagnostics=json"]
FIXTURE_RUNS = "tests/golden/DIGITAL/fixtures/librelane-3.0.17/sky130A"


# --- deterministic byte helpers -----------------------------------------------------------------------------

def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def text(value: str) -> bytes:
    return value.encode("utf-8")


def jdump(value, indent: int = 2) -> bytes:
    return (json.dumps(value, indent=indent, ensure_ascii=False) + "\n").encode("utf-8")


# --- fixtures: the hand-made spm block ----------------------------------------------------------------------

@dataclass(frozen=True)
class Pin:
    name: str
    direction: str
    use: str
    layer: str
    rect: tuple[float, float, float, float]   # microns
    label: str | None = ""                    # GDS label text ("" = the pin name, None = no label)


SPM_PINS = (
    Pin("VPWR", "INOUT", "POWER", "met1", (0, 76, 2, 78)),
    Pin("VGND", "INOUT", "GROUND", "met1", (0, 2, 2, 4)),
    Pin("a", "INPUT", "SIGNAL", "met1", (0, 30, 1, 31)),
    Pin("b", "INPUT", "SIGNAL", "met1", (0, 40, 1, 41)),
    Pin("y", "OUTPUT", "SIGNAL", "met1", (99, 40, 100, 41)),
)
SPM_SIZE = (100, 80)
SPM_OBS = (("met1", (5, 5, 95, 75)), ("li1", (0, 0, 100, 80)))

# sky130 GDS layers: drawing / pin / label (open_pdks sky130A cifinput; the Magic cases read them).
GDS_LAYERS = {"li1": (67, 20, 16, 5), "met1": (68, 20, 16, 5), "met2": (69, 20, 16, 5)}
INV = "sky130_fd_sc_hd__inv_1"


def _um(value: float) -> str:
    text_ = f"{value:.3f}".rstrip("0").rstrip(".")
    return text_ if text_ not in ("-0", "") else "0"


def lef_text(macro: str, pins=SPM_PINS, size=SPM_SIZE, obs=SPM_OBS, busbit: str = "[]") -> str:
    lines = ["VERSION 5.7 ;", 'NAMESCASESENSITIVE ON ;', f'BUSBITCHARS "{busbit}" ;', 'DIVIDERCHAR "/" ;',
             f"MACRO {macro}", "  CLASS BLOCK ;", f"  FOREIGN {macro} ;", "  ORIGIN 0 0 ;",
             f"  SIZE {_um(size[0])} BY {_um(size[1])} ;"]
    for pin in pins:
        x1, y1, x2, y2 = pin.rect
        lines += [f"  PIN {pin.name}", f"    DIRECTION {pin.direction} ;", f"    USE {pin.use} ;", "    PORT",
                  f"      LAYER {pin.layer} ;", f"        RECT {_um(x1)} {_um(y1)} {_um(x2)} {_um(y2)} ;",
                  "    END", f"  END {pin.name}"]
    lines.append("  OBS")
    for layer, (x1, y1, x2, y2) in obs:
        lines += [f"    LAYER {layer} ;", f"      RECT {_um(x1)} {_um(y1)} {_um(x2)} {_um(y2)} ;"]
    lines += ["  END", f"END {macro}", "", "END LIBRARY", ""]
    return "\n".join(lines)


def _nm(value: float) -> int:
    return round(value * 1000)


def inv_structure(variant: int = 0) -> bytes:
    """A tiny stand-in for the standard cell (not the PDK's): li1 body, met1 rails; ``variant`` moves one edge."""
    return g.structure(INV, [g.rect(67, 20, 0, 0, 460, 2720 + variant),
                             g.rect(68, 20, 0, -240, 460, 240), g.rect(68, 20, 0, 2480, 460, 2960)])


def block_structure(name: str, pins=SPM_PINS, size=SPM_SIZE, extra_x: float = 0.0, cells: int = 4) -> bytes:
    """The block's top structure: pin shapes with labels, a met1 core ring, ``cells`` inverter placements and a
    li1 outline ``extra_x`` µm wider than the LEF box (DF-IMP-06)."""
    elements = [g.rect(67, 20, 0, 0, _nm(size[0] + extra_x), _nm(size[1]))]
    for pin in pins:
        drawing, pin_dt, _label_dt = GDS_LAYERS[pin.layer][1:]
        layer = GDS_LAYERS[pin.layer][0]
        x1, y1, x2, y2 = (_nm(v) for v in pin.rect)
        elements += [g.rect(layer, drawing, x1, y1, x2, y2), g.rect(layer, pin_dt, x1, y1, x2, y2)]
        label = pin.name if pin.label == "" else pin.label
        if label is not None:
            elements.append(g.text(layer, GDS_LAYERS[pin.layer][3], ((x1 + x2) // 2, (y1 + y2) // 2), label))
    elements.append(g.rect(68, 20, _nm(5), _nm(5), _nm(95), _nm(6)))
    elements += [g.sref(INV, (_nm(10 + 5 * i), _nm(10))) for i in range(cells)]
    return g.structure(name, elements)


def block_gds(name: str, *, pins=SPM_PINS, extra_x: float = 0.0, inv_variant: int = 0, libname: str = "") -> bytes:
    return g.library(libname or name, [inv_structure(inv_variant), block_structure(name, pins, extra_x=extra_x)])


def structure_range(data: bytes, name: str) -> bytes:
    """The bytes of structure ``name`` (BGNSTR to ENDSTR) in a GDS stream: what a GDS write must copy (DF-IMP-10)."""
    offset, start, current = 0, None, None
    while offset + 4 <= len(data):
        length, rtype = struct.unpack(">HB", data[offset:offset + 3])
        if length == 0:
            break
        if rtype == 0x05:
            start = offset
        elif rtype == 0x06:
            current = data[offset + 4:offset + length].rstrip(b"\0").decode("ascii")
        elif rtype == 0x07 and current == name and start is not None:
            return data[start:offset + length]
        offset += length
    raise ValueError(f"no structure {name}")


def verilog_module(module: str, ports=("VPWR", "VGND", "a", "b", "y"), header: bool = False) -> str:
    kinds = {"VPWR": "inout", "VGND": "inout", "y": "output"}
    decl = [f"  {kinds.get(port, 'input')} {port};" for port in ports]
    head = "// black-box module of the hand-made spm block (DF fixture)\n(* blackbox *)\n" if header else ""
    return f"{head}module {module}({', '.join(ports)});\n" + "\n".join(decl) + "\nendmodule\n"


SPICE = ".subckt spm VPWR VGND a b y\nX0 a VGND VPWR y sky130_fd_sc_hd__inv_1\n.ends\n"
LIB = ('library (spm_tt_025C_1v80) {\n  delay_model : table_lookup ;\n  cell (spm) {\n    area : 8000 ;\n'
       '    pin (a) { direction : input ; }\n    pin (y) { direction : output ; }\n  }\n}\n')
SPEF = ('*SPEF "IEEE 1481-2009"\n*DESIGN "spm"\n*DATE "0"\n*VENDOR "hand-made"\n*PROGRAM "DF fixture"\n'
        '*VERSION "0"\n*DESIGN_FLOW "NETLIST_TYPE_VERILOG"\n*DIVIDER /\n*DELIMITER :\n*BUS_DELIMITER []\n'
        '*T_UNIT 1 NS\n*C_UNIT 1 PF\n*R_UNIT 1 OHM\n*L_UNIT 1 HENRY\n')
METRICS = '{\n    "design__instance__count": 4,\n    "route__drc_errors": 0\n}\n'


def spm_views() -> dict[str, bytes]:
    """The view files of the hand-made spm block, by file name."""
    return {"spm.gds": block_gds("spm"), "spm.lef": text(lef_text("spm")), "spm.vh": text(verilog_module("spm", header=True)),
            "spm.pnl.v": text(verilog_module("spm")), "spm.nl.v": text(verilog_module("spm")),
            "spm.spice": text(SPICE), "spm.lib": text(LIB), "spm.nom.spef": text(SPEF), "metrics.json": text(METRICS)}


def project_file(pdk: dict = PDK) -> bytes:
    """A minimal ``hefesto.project`` (app/project_file.hpp: keys in byte order, two-space indent)."""
    return jdump({"format": "hefesto.project",
                  "pdk": {"family": pdk["family"], "libraries": [pdk["scl"]], "variant": pdk["variant"],
                          "version": pdk["version"]},
                  "version": 1})


# --- the block manifest (digital-flow-block-import, Requirement "Block storage and manifest") ----------------

def file_entry(path: str, data: bytes) -> dict:
    return {"path": path, "sha256": sha256(data), "bytes": len(data)}


def corner_folder(key: str) -> str:
    return key.replace("*", "_")


def manifest(name: str, representation: str, source: dict, views: dict, *, pdk: dict | None = None,
             halo: str | None = None, extraction: str | None = None, checks: list | None = None) -> dict:
    """The manifest value in grammar order; optional members only when they differ from their default."""
    pdk_value = pdk or {"name": PDK["variant"], "version": PDK["version"]}
    value = {"hefesto_block": 1, "name": name, "representation": representation, "pdk": pdk_value,
             "source": source, "views": {k: views[k] for k in sorted(views)}}
    if halo not in (None, "0"):
        value["halo"] = halo
    if extraction not in (None, "abstract"):
        value["extraction"] = extraction
    if checks:
        value["checks"] = checks
    return value


def stored_views(files: dict[str, dict[str, bytes] | bytes]) -> tuple[dict, dict[str, bytes]]:
    """``{view: {file name: bytes}}`` or ``{view: {corner: {file name: bytes}}}`` as manifest views and the stored
    files by block-relative path."""
    views, stored = {}, {}
    for view, content in files.items():
        if all(isinstance(v, bytes) for v in content.values()):
            views[view] = [file_entry(f"{view}/{n}", d) for n, d in content.items()]
            stored.update({f"{view}/{n}": d for n, d in content.items()})
            continue
        corners = {}
        for corner in sorted(content):
            folder = f"{view}/{corner_folder(corner)}"
            corners[corner] = [file_entry(f"{folder}/{n}", d) for n, d in content[corner].items()]
            stored.update({f"{folder}/{n}": d for n, d in content[corner].items()})
        views[view] = corners
    return views, stored


def stored_block(prefix: str, name: str, files: dict, *, source: dict | None = None, pdk: dict | None = None,
                 representation: str = "full") -> dict[str, bytes]:
    """A block folder as Hefesto stores it (``<prefix>/blocks/<name>/``), manifest included."""
    views, stored = stored_views(files)
    src = source or {"kind": "files", "origin": f"{name} (DF fixture)"}
    out = {f"{prefix}/blocks/{name}/{path}": data for path, data in stored.items()}
    out[f"{prefix}/blocks/{name}/block.json"] = jdump(manifest(name, representation, src, views, pdk=pdk))
    return out


# --- the case model ------------------------------------------------------------------------------------------

@dataclass(frozen=True)
class Row:
    id: str
    capability: str
    inputs: str
    captures: str
    requirements: list[str]


@dataclass
class DigitalCase:
    id: str
    status: str
    round: str
    reference: str
    comparators: list[str]
    replay: str
    gate: str = ""
    note: str = ""
    requires_commands: list[str] = field(default_factory=list)
    files: dict[str, bytes] = field(default_factory=dict)        # case-relative path -> bytes
    outputs: list[tuple[str, str, list[str]]] = field(default_factory=list)
    tcl: TclCase | None = None                                   # magic-g1 cases (case.toml through tclcase.py)
    netgen: str | None = None                                    # magic-g1 netgen case: its case.toml text


def read_rows() -> dict[str, Row]:
    rows = {}
    for line in CASES_MD.read_text(encoding="utf-8").splitlines():
        if not re.match(r"^\| DF-[A-Z]+-\d\d ", line):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split(" | ")]
        if len(cells) != 5:
            raise SystemExit(f"{CASES_MD}: malformed row {line[:40]}")
        rows[cells[0]] = Row(cells[0], cells[1], cells[2], cells[3], [r.strip() for r in cells[4].split(";")])
    return rows


def spec_headings(capability: str) -> set[str]:
    spec = (SPECS / capability / "spec.md").read_text(encoding="utf-8")
    return set(re.findall(r"^### Requirement: (.+?)\s*$", spec, re.MULTILINE))


def oracle(case_id: str, steps: list[dict], facts: dict, generated: list[dict] | None = None) -> bytes:
    value = {"schema": 1, "id": case_id,
             "pdk": {"name": PDK["variant"], "version": PDK["version"], "scl": PDK["scl"]},
             "steps": steps, "facts": facts}
    if generated:
        value["generated"] = generated
    return jdump(value)


def cli_step(name: str, args: list[str], expect: dict) -> dict:
    return {"name": name, "mode": "cli", "args": [*CLI, *args], "expect": expect}


def unit_step(name: str, operation: dict, expect: dict) -> dict:
    return {"name": name, "mode": "unit", "operation": operation, "expect": expect}


def diag(code: str, *contains: str) -> dict:
    return {"code": code, "contains": list(contains)}


def hand_case(case_id: str, reference: str, comparators: list[str], replay: str, files: dict[str, bytes],
              steps: list[dict], facts: dict, *, note: str = "", outputs=None, generated=None) -> DigitalCase:
    all_files = {**files, "expected/hand/oracle.json": oracle(case_id, steps, facts, generated)}
    outs = [("expected/hand/oracle.json", "digital-json", [])] + list(outputs or [])
    return DigitalCase(case_id, "hand-r1", "R1", reference, comparators, replay, note=note,
                       requires_commands=["block"], files=all_files, outputs=outs)


# --- R1 hand cases: import -------------------------------------------------------------------------------------

def macros_config(entries: dict) -> bytes:
    return jdump({"DESIGN_NAME": "top", "MACROS": entries}, indent=4)


def df_imp_01() -> DigitalCase:
    """The spm run fixture's final/ imported (gate G1-LL met: capture PR #176 merged)."""
    final = REPO / FIXTURE_RUNS / "spm" / "runs" / "fixture" / "final"
    copies = {"gds/spm.gds": final / "gds" / "spm.gds", "lef/spm.lef": final / "lef" / "spm.lef",
              "vh/spm.vh": final / "vh" / "spm.vh", "pnl/spm.pnl.v": final / "pnl" / "spm.pnl.v"}
    files = {"input/project/hefesto.project": project_file()}
    expect = {"exit": 0,
              "files": {f"project/blocks/spm/{rel}": {"sha256": sha256(src.read_bytes()), "bytes": src.stat().st_size}
                        for rel, src in copies.items()},
              "json_subset": {"project/blocks/spm/block.json": {"hefesto_block": 1, "name": "spm",
                                                                "representation": "full"}},
              "absent": ["project/blocks/spm/render", "project/blocks/.spm.tmp"]}
    steps = [cli_step("import the fixture's final/",
                      ["--project=project", "--block-import", "{repo}/" + FIXTURE_RUNS + "/spm/runs/fixture/final"],
                      expect)]
    facts = {"source": f"{FIXTURE_RUNS}/spm/runs/fixture/final (LibreLane 3.0.17, sky130A, Classic flow)",
             "views": "gds primary (klayout_gds and mag_gds attachments), lef, def, mag, nl, pnl, vh, spice, sdc, "
                      "json_h, lib/sdf/spef corner folders; render/ and metrics.csv are not views",
             "copies": "byte-identical to the fixture files"}
    case = hand_case("DF-IMP-01", "hand oracle on the spm run fixture (manifest, stored views and corner folders)",
                     ["digital-json", "file hashes"], "cli", files, steps, facts,
                     note=f"Reads {FIXTURE_RUNS}/spm/runs/fixture/final ({{repo}} in the step arguments).")
    case.status = "fixture-g1-ll"
    case.gate = "G1-LL"
    return case


def df_imp_02() -> DigitalCase:
    views = spm_views()
    gds_gz, lef_gz = gzip_bytes(views["spm.gds"]), gzip_bytes(views["spm.lef"])
    sources = {"input/design/macros/spm/gds/spm.gds.gz": gds_gz, "input/design/macros/spm/lef/spm.lef.gz": lef_gz,
               "input/design/macros/spm/vh/spm.vh": views["spm.vh"],
               "input/design/macros/spm/pnl/spm.pnl.v": views["spm.pnl.v"],
               "input/design/macros/spm/spef/spm.nom.spef": views["spm.nom.spef"]}
    entry = {"gds": ["dir::macros/spm/gds/spm.gds.gz"], "lef": ["dir::macros/spm/lef/spm.lef.gz"],
             "vh": ["dir::macros/spm/vh/spm.vh"], "pnl": ["dir::macros/spm/pnl/spm.pnl.v"],
             "spef": {"nom_*": ["dir::macros/spm/spef/spm.nom.spef"]},
             "instances": {"u_spm": {"location": [100, 50], "orientation": "S"}}}
    stored_files = {"gds": {"spm.gds.gz": gds_gz}, "lef": {"spm.lef.gz": lef_gz}, "pnl": {"spm.pnl.v": views["spm.pnl.v"]},
                    "spef": {"nom_*": {"spm.nom.spef": views["spm.nom.spef"]}}, "vh": {"spm.vh": views["spm.vh"]}}
    manifest_views, stored = stored_views(stored_files)
    expected = manifest("spm", "full", {"kind": "macro", "origin": "design/config.json"}, manifest_views)
    files = {**sources, "input/design/config.json": macros_config({"spm": entry}),
             "input/project/hefesto.project": project_file(), "expected/hand/block.json": jdump(expected)}
    steps = [cli_step("import the MACROS entry", ["--project=project", "-c", "block import design/config.json -macro spm"],
                      {"files": {f"project/blocks/spm/{path}": {"sha256": sha256(d), "bytes": len(d)}
                                 for path, d in stored.items()},
                       "json": {"project/blocks/spm/block.json": {"expected": "expected/hand/block.json",
                                                                  "comparator": "digital-json",
                                                                  "ignore": ["source.origin"]}},
                       "absent": ["project/blocks/spm/instances", "project/blocks/spm/gds/spm.gds"]})]
    facts = {"stored copies": "byte-identical to the sources, compression kept (gds and lef stay .gz)",
             "views": "gds, lef, pnl, spef (corner key nom_* in folder nom__), vh; instances ignored by import",
             "representation": "full, because a GDS view exists"}
    return hand_case("DF-IMP-02", "hand oracle (manifest value, stored files, byte equality of the copies)",
                     ["digital-json", "file hashes"], "cli", files, steps, facts,
                     note="Hand-made spm views stand in for the spm run fixture until G1-LL.",
                     outputs=[("expected/hand/block.json", "digital-json", [])])


def df_imp_03() -> DigitalCase:
    files = {"input/design/gds/sram.gds": block_gds("sram"), "input/project/hefesto.project": project_file(),
             "input/design/config.json": macros_config({"sram": {"gds": ["dir::gds/sram.gds"], "lef": []}})}
    steps = [cli_step("import an entry without LEF", ["--project=project", "-c", "block import design/config.json -macro sram"],
                      {"diagnostics": [diag("DIGITAL-BLOCK-001", "LEF")], "absent": ["project/blocks/sram"]})]
    return hand_case("DF-IMP-03", "hand oracle (diagnostic, no files written)", ["diagnostics list"], "cli", files,
                     steps, {"rule": "a source with no LEF view is refused (Import sources); nothing is created"})


def df_imp_04() -> DigitalCase:
    views = spm_views()
    files = {"input/design/macros/spm/spm.gds": views["spm.gds"], "input/design/macros/spm/spm.lef": views["spm.lef"],
             "input/design/macros/spm/spm.lib": views["spm.lib"], "input/project/hefesto.project": project_file(),
             "input/design/config.json": macros_config({"spm": {
                 "gds": ["dir::macros/spm/spm.gds"], "lef": ["dir::macros/spm/spm.lef"],
                 "lib": {"*_tt_025C_1v80": ["dir::macros/spm/spm.lib"]}}})}
    stored_files = {"gds": {"spm.gds": views["spm.gds"]}, "lef": {"spm.lef": views["spm.lef"]},
                    "lib": {"*_tt_025C_1v80": {"spm.lib": views["spm.lib"]}}}
    manifest_views, stored = stored_views(stored_files)
    expected = manifest("spm", "full", {"kind": "macro", "origin": "design/config.json"}, manifest_views)
    files["expected/hand/block.json"] = jdump(expected)
    steps = [cli_step("import a wildcard corner", ["--project=project", "-c", "block import design/config.json -macro spm"],
                      {"files": {"project/blocks/spm/lib/__tt_025C_1v80/spm.lib":
                                 {"sha256": sha256(views["spm.lib"]), "bytes": len(views["spm.lib"])}},
                       "json": {"project/blocks/spm/block.json": {"expected": "expected/hand/block.json",
                                                                  "comparator": "digital-json",
                                                                  "ignore": ["source.origin"]}},
                       "absent": ["project/blocks/spm/lib/*_tt_025C_1v80"]})]
    assert "lib/__tt_025C_1v80/spm.lib" in stored
    return hand_case("DF-IMP-04", "hand oracle (stored folder name and manifest key)", ["digital-json", "file hashes"],
                     "cli", files, steps, {"folder": "* stored as _: lib/__tt_025C_1v80/spm.lib",
                                           "manifest key": "*_tt_025C_1v80, unchanged"},
                     outputs=[("expected/hand/block.json", "digital-json", [])])


def _manifest_bytes(**changes) -> bytes:
    views = spm_views()
    value = manifest("spm", "full", {"kind": "files", "origin": "spm (DF fixture)"},
                     stored_views({"gds": {"spm.gds": views["spm.gds"]}, "lef": {"spm.lef": views["spm.lef"]}})[0])
    value.update(changes)
    return jdump(value)


def df_imp_05() -> DigitalCase:
    views = spm_views()
    escaping = json.loads(_manifest_bytes())
    escaping["views"]["lef"][0]["path"] = "../../etc/passwd"
    files = {"input/escape/hefesto.project": project_file(), "input/escape/blocks/spm/block.json": jdump(escaping),
             "input/escape/blocks/spm/gds/spm.gds": views["spm.gds"],
             "input/newer/hefesto.project": project_file(), "input/newer/blocks/spm/block.json": _manifest_bytes(hefesto_block=2),
             "input/newer/blocks/spm/gds/spm.gds": views["spm.gds"], "input/newer/blocks/spm/lef/spm.lef": views["spm.lef"]}
    steps = [cli_step("manifest path outside the block", ["--project=escape", "-c", "block info spm"],
                      {"diagnostics": [diag("DIGITAL-BLOCK-003", "../../etc/passwd")]}),
             cli_step("manifest of a newer version", ["--project=newer", "-c", "block info spm"],
                      {"diagnostics": [diag("DIGITAL-BLOCK-002", "2", "1")]})]
    return hand_case("DF-IMP-05", "hand oracle (rejection diagnostics; no read outside the block)",
                     ["diagnostics list"], "cli", files, steps,
                     {"escape": "a path with a .. segment is refused before any read (Untrusted block views)",
                      "version": "hefesto_block 2 > supported 1: refused naming both versions"},
                     note="A unit test also checks, through a recording file system, that nothing outside blocks/spm/ is read.")


def _run_final(prefix: str, gds: bytes, lef: bytes, pnl: bytes) -> dict[str, bytes]:
    return {f"{prefix}/final/gds/spm.gds": gds, f"{prefix}/final/lef/spm.lef": lef, f"{prefix}/final/pnl/spm.pnl.v": pnl}


def df_imp_06() -> DigitalCase:
    views = spm_views()
    wide = block_gds("spm", extra_x=0.2)
    files = {"input/wide/hefesto.project": project_file(), "input/renamed/hefesto.project": project_file(),
             **_run_final("input/runs/wide", wide, views["spm.lef"], views["spm.pnl.v"]),
             **_run_final("input/runs/renamed", views["spm.gds"], views["spm.lef"], text(verilog_module("spm_top")))}
    steps = [cli_step("GDS wider than the LEF box", ["--project=wide", "--block-import", "runs/wide/final"],
                      {"exit": 0, "diagnostics": [diag("DIGITAL-BLOCK-007", "0.2", "right")],
                       "json_subset": {"wide/blocks/spm/block.json": {"checks": [{"check": 4, "severity": "warning"}]}}}),
             cli_step("pnl module renamed", ["--project=renamed", "--block-import", "runs/renamed/final"],
                      {"exit": 0, "diagnostics": [diag("DIGITAL-BLOCK-007", "pnl", "spm_top")],
                       "json_subset": {"renamed/blocks/spm/block.json": {"checks": [{"check": 3,
                                                                                     "severity": "warning"}]}}})]
    facts = {"check 4": "GDS top bbox (0,0)-(100.2,80) um vs LEF box (0,0)-(100,80) um, grid 0.005 um: 0.2 um "
                        "beyond on the right (tolerance one grid)",
             "check 3": "pnl declares module spm_top, not spm",
             "checks member": "the warnings are stored in check order; the message text is the core's (not compared)"}
    return hand_case("DF-IMP-06", "hand oracle on edited fixture copies", ["diagnostics list", "port table"], "cli",
                     files, steps, facts,
                     note="Each import runs in its own project; json_subset compares only the check numbers and "
                          "severities of the stored checks member.")


def df_imp_07() -> DigitalCase:
    steps = [unit_step("switch full -> abstract -> undo",
                       {"block": "spm", "place": {"parent": "top", "instance": "u_spm",
                                                  "transform": [0, 1, 1000, -1, 0, 2000]},
                        "commands": ["block representation spm abstract", "block info spm", "undo"]},
                       {"transform_after_switch": [0, 1, 1000, -1, 0, 2000], "instance": "u_spm",
                        "representation_after_switch": "abstract", "info": "representation abstract",
                        "abstract_geometry": "LEF pins and OBS only", "representation_after_undo": "full"})]
    return hand_case("DF-IMP-07", "hand oracle (transform before and after, undo)", ["unit replay"], "unit",
                     _stored_spm_project("input/project"), steps,
                     {"rule": "a representation switch changes no instance; one undo restores (Abstract and full "
                              "representations; Block commands)"})


def _stored_spm_project(prefix: str, pdk: dict | None = None) -> dict[str, bytes]:
    views = spm_views()
    files = {f"{prefix}/hefesto.project": project_file()}
    files.update(stored_block(prefix, "spm", {"gds": {"spm.gds": views["spm.gds"]}, "lef": {"spm.lef": views["spm.lef"]},
                                               "lib": {"*_tt_025C_1v80": {"spm.lib": views["spm.lib"]}},
                                               "def": {"spm.def": DEF_SPM}}, pdk=pdk))
    return files


DBUS_PINS = (
    Pin("VPWR", "INOUT", "POWER", "met1", (0, 18, 2, 20)),
    Pin("VGND", "INOUT", "GROUND", "met1", (0, 0, 2, 2)),
    Pin("data[3]", "INPUT", "SIGNAL", "met1", (0, 8, 1, 9), label="data<3>"),
    Pin("en", "INPUT", "SIGNAL", "met1", (19, 8, 20, 9), label=None),
)


def df_imp_08() -> DigitalCase:
    gds = g.library("dbus", [inv_structure(), block_structure("dbus", DBUS_PINS, size=(20, 20), cells=1)])
    lef = text(lef_text("dbus", DBUS_PINS, size=(20, 20), obs=(("met1", (5, 5, 15, 15)),)))
    files = {"input/project/hefesto.project": project_file(), "input/runs/dbus/final/gds/dbus.gds": gds,
             "input/runs/dbus/final/lef/dbus.lef": lef}
    ports = [{"index": 1, "name": "VPWR", "direction": "inout", "use": "power"},
             {"index": 2, "name": "VGND", "direction": "inout", "use": "ground"},
             {"index": 3, "name": "data<3>", "lef_name": "data[3]", "direction": "input", "use": "signal"},
             {"index": 4, "name": "en", "direction": "input", "use": "signal", "label_from": "LEF port geometry"}]
    steps = [cli_step("import", ["--project=project", "--block-import", "runs/dbus/final"],
                      {"exit": 0, "diagnostics": [diag("DIGITAL-BLOCK-015", "en")]}),
             unit_step("port table of the full representation", {"block": "dbus", "representation": "full"},
                       {"ports": ports, "supply_pins": ["VPWR", "VGND"]})]
    return hand_case("DF-IMP-08", "hand oracle (port names, indices, directions; warning)",
                     ["diagnostics list", "port table"], "cli", files, steps,
                     {"bus bit": "LEF data[3] matches GDS label data<3> (single []/<> swap, Q-DIGITAL-6); the port "
                                 "keeps the GDS name and the LEF index 3",
                      "missing label": "en has no GDS label: a port label is made from its LEF rectangle "
                                       "(19,8)-(20,9) um and DIGITAL-BLOCK-015 names it"})


def df_imp_09() -> DigitalCase:
    steps = [unit_step("paint into the block cell", {"edit": "spm", "commands": ["box 10um 10um 11um 11um", "paint metal1"]},
                       {"diagnostics": [diag("DIGITAL-BLOCK-008", "spm")], "block_unchanged": True}),
             unit_step("detach", {"commands": ["block detach spm spm_edit"]},
                       {"new_cell": "spm_edit", "editable": True, "same_geometry_and_ports_as": "spm",
                        "block_unchanged": True, "block_read_only": True})]
    return hand_case("DF-IMP-09", "hand oracle (refusal, detach)", ["unit replay"], "unit",
                     _stored_spm_project("input/project"), steps,
                     {"rule": "block cells are read-only (Read-only block cells); detach copies them as ordinary cells"})


def df_imp_10() -> DigitalCase:
    files = _stored_spm_project("input/project")
    source = files["input/project/blocks/spm/gds/spm.gds"]
    spm_bytes = structure_range(source, "spm")
    inv_bytes = structure_range(source, INV)
    steps = [unit_step("GDS write with the full block", {"top": "top", "place": {"block": "spm", "instance": "u_spm"},
                                                         "commands": ["gds write out.gds"]},
                       {"structures_copied": {"spm": {"sha256": sha256(spm_bytes), "bytes": len(spm_bytes)},
                                              INV: {"sha256": sha256(inv_bytes), "bytes": len(inv_bytes)}}})]
    return hand_case("DF-IMP-10", "the source GDS structure bytes", ["stream_elements (byte ranges)"], "unit", files,
                     steps, {"rule": "the spm and sky130_fd_sc_hd__inv_1 structures of out.gds are the BGNSTR..ENDSTR "
                                     "bytes of blocks/spm/gds/spm.gds (Read-only block cells; gds-write)"})


def df_imp_11() -> DigitalCase:
    files = _stored_spm_project("input/project")
    lib_path = "input/project/blocks/spm/lib/__tt_025C_1v80/spm.lib"
    files[lib_path] = files[lib_path].replace(b"area : 8000", b"area : 8001")
    steps = [cli_step("reopen with an edited attachment", ["--project=project", "-c", "block info spm"],
                      {"diagnostics": [diag("DIGITAL-BLOCK-009", "lib/__tt_025C_1v80/spm.lib")]})]
    return hand_case("DF-IMP-11", "hand oracle (hash-mismatch warning)", ["unit replay"], "cli", files, steps,
                     {"rule": "the stored spm.lib no longer matches the manifest SHA-256: a warning names the file and "
                              "the block still loads (Attached views)"})


DEF_SPM = text("\n".join([
    "VERSION 5.8 ;", 'DIVIDERCHAR "/" ;', 'BUSBITCHARS "[]" ;', "DESIGN spm ;", "UNITS DISTANCE MICRONS 1000 ;",
    "DIEAREA ( 0 0 ) ( 100000 80000 ) ;",
    "COMPONENTS 1 ;", f"- u0 {INV} + PLACED ( 10000 10000 ) N ;", "END COMPONENTS",
    "PINS 2 ;", "- a + NET a + DIRECTION INPUT + USE SIGNAL", "  + LAYER met1 ( -500 -500 ) ( 500 500 )",
    "  + PLACED ( 500 30500 ) N ;", "- y + NET y + DIRECTION OUTPUT + USE SIGNAL",
    "  + LAYER met1 ( -500 -500 ) ( 500 500 )", "  + PLACED ( 99500 40500 ) N ;", "END PINS",
    "NETS 2 ;", "- a ( PIN a ) ( u0 A ) + USE SIGNAL", "  + ROUTED met1 ( 1000 30500 ) ( 10000 30500 ) ;",
    "- y ( PIN y ) ( u0 Y ) + USE SIGNAL", "  + ROUTED met1 ( 12000 40500 ) ( 99000 40500 ) ;", "END NETS",
    "END DESIGN", ""]))


def df_imp_12() -> DigitalCase:
    labels = [{"text": "a", "type": "metal1", "at_um": [5.5, 30.5], "at_internal": [1100, 6100]},
              {"text": "y", "type": "metal1", "at_um": [55.5, 40.5], "at_internal": [11100, 8100]}]
    steps = [unit_step("open the DEF view", {"block": "spm", "commands": ["block info spm"], "open_def": True,
                                             "pdk_lefs": ["sky130_fd_sc_hd__nom.tlef", "sky130_fd_sc_hd.lef"]},
                       {"cell": "spm__def", "read_only": True, "labels": labels, "block_unchanged": True,
                        "gds_output": "spm__def is never written"})]
    return hand_case("DF-IMP-12", "hand oracle (labels at the DEF net coordinates)", ["mag_backup of spm__def"], "unit",
                     _stored_spm_project("input/project"), steps,
                     {"label rule": "def-read 'Route painting and net labels': the first rectangle of each ROUTED "
                                    "statement gets the net name at its centre; for a straight met1 segment the "
                                    "centre is the segment midpoint whatever the end extension",
                      "a": "( 1000 30500 ) ( 10000 30500 ) -> (5.5, 30.5) um = (1100, 6100) internal",
                      "y": "( 12000 40500 ) ( 99000 40500 ) -> (55.5, 40.5) um = (11100, 8100) internal"})


def df_imp_13() -> DigitalCase:
    pins_ay = tuple(pin for pin in SPM_PINS if pin.name != "b")
    files = _stored_spm_project("input/project")
    files.update(_run_final("input/runs/new", block_gds("spm", pins=pins_ay), text(lef_text("spm", pins=pins_ay)),
                            text(verilog_module("spm", ports=("VPWR", "VGND", "a", "y")))))
    steps = [unit_step("update with pin b removed",
                       {"place": [{"parent": "top", "instance": "u_spm", "transform": [1, 0, 0, 0, 1, 0]},
                                  {"parent": "top", "instance": "u_spm_1", "transform": [1, 0, 40000, 0, 1, 0]}],
                        "commands": ["block update spm -yes"], "source": "runs/new/final"},
                       {"changes": {"views_changed": ["gds", "lef", "pnl"], "pins_removed": ["b"], "pins_added": [],
                                    "pins_renamed": [], "pins_moved": []},
                        "transforms_kept": True, "warnings": [diag("DIGITAL-PLACE-007", "u_spm"),
                                                               diag("DIGITAL-PLACE-007", "u_spm_1")],
                        "parent_property": {"HEFESTO_BLOCK_STALE": "u_spm u_spm_1"},
                        "after_undo": {"pins": ["VPWR", "VGND", "a", "b", "y"], "HEFESTO_BLOCK_STALE": None}})]
    return hand_case("DF-IMP-13", "hand oracle (change list, instance warnings, undo)", ["unit replay"], "unit", files,
                     steps, {"rule": "Block update steps 1-4; the stale list is a Tcl list in instance order "
                                     "(Q-DIGITAL-15); the update is one undo group"})


def df_imp_14() -> DigitalCase:
    files = {"input/project/hefesto.project": project_file(), "input/design/gds/spm.gds": spm_views()["spm.gds"],
             "input/design/config.json": macros_config({"spm": {"gds": ["dir::gds/spm.gds"],
                                                                 "lef": ["refg::$DESIGN_DIR/lef/spm.lef"]}})}
    steps = [cli_step("refg:: path", ["--project=project", "-c", "block import design/config.json -macro spm"],
                      {"diagnostics": [diag("DIGITAL-BLOCK-010", "refg::"), diag("DIGITAL-BLOCK-001", "LEF")],
                       "absent": ["project/blocks/spm"]})]
    return hand_case("DF-IMP-14", "hand oracle (diagnostic, no files written)", ["diagnostics list"], "cli", files,
                     steps, {"rule": "refg:: is not supported (Untrusted block views): the lef view is skipped, so no "
                                     "LEF view remains and import fails"})


def df_imp_15() -> DigitalCase:
    steps = [unit_step("open on iPadOS", {"platform": "ipados", "commands": ["block info spm", "block import x",
                                                                             "block update spm"]},
                       {"loaded": True, "representation": "full",
                        "diagnostics": [diag("DIGITAL-BLOCK-011", "import"), diag("DIGITAL-BLOCK-011", "update")]})]
    return hand_case("DF-IMP-15", "hand oracle (iPadOS platform flag)", ["unit replay"], "unit",
                     _stored_spm_project("input/project"), steps,
                     {"rule": "stored blocks load on every platform; import and update are desktop-only (Q-DIGITAL-1)"})


def df_imp_18() -> DigitalCase:
    views = spm_views()
    ctrl = block_gds("ctrl")
    ctrl_changed = block_gds("ctrl", inv_variant=1)
    files = {"input/shared/hefesto.project": project_file(), "input/clash/hefesto.project": project_file(),
             "input/otherpdk/hefesto.project": project_file()}
    lef = {"lef": {"spm.lef": views["spm.lef"]}}
    files.update(stored_block("input/shared", "spm", {"gds": {"spm.gds": views["spm.gds"]}, **lef}))
    files.update(stored_block("input/shared", "ctrl", {"gds": {"ctrl.gds": ctrl}, "lef": {"ctrl.lef": text(lef_text("ctrl"))}}))
    files.update(stored_block("input/clash", "spm", {"gds": {"spm.gds": views["spm.gds"]}, **lef}))
    files.update(stored_block("input/clash", "ctrl", {"gds": {"ctrl.gds": ctrl_changed},
                                                      "lef": {"ctrl.lef": text(lef_text("ctrl"))}}))
    files.update(stored_block("input/otherpdk", "gfblk", {"gds": {"gfblk.gds": block_gds("gfblk")},
                                                          "lef": {"gfblk.lef": text(lef_text("gfblk"))}}, pdk=GF_PDK))
    same = sha256(structure_range(views["spm.gds"], INV)) == sha256(structure_range(ctrl, INV))
    differs = sha256(structure_range(ctrl, INV)) != sha256(structure_range(ctrl_changed, INV))
    assert same and differs
    steps = [unit_step("identical subcells", {"project": "shared", "place": ["spm", "ctrl"], "representation": "full"},
                       {"cells_named": {INV: 1}, "diagnostics": []}),
             unit_step("differing subcell", {"project": "clash", "load_order": ["spm", "ctrl"]},
                       {"diagnostics": [diag("DIGITAL-BLOCK-016", "ctrl", INV, "blocks/spm/gds/spm.gds",
                                             "blocks/ctrl/gds/ctrl.gds")],
                        "representation": {"spm": "full", "ctrl": "abstract"}}),
             unit_step("block for another PDK", {"project": "otherpdk", "place": ["gfblk"]},
                       {"diagnostics": [diag("DIGITAL-BLOCK-017", "gf180mcuD")], "placed": False})]
    return hand_case("DF-IMP-18", "hand oracle", ["diagnostics", "files read"], "unit", files, steps,
                     {"shared": f"{INV} has the same structure bytes in spm.gds and ctrl.gds (SHA-256 equal)",
                      "clash": f"one coordinate of {INV} differs in the clash project's ctrl.gds (one byte)",
                      "pdk": "gfblk's manifest names gf180mcuD in a sky130A project (Q-DIGITAL-17)"})


TOP_MAG = text("magic\ntech sky130A\nmagscale 1 2\ntimestamp 0\nuse spm u_spm\ntimestamp 0\n"
               "transform 1 0 0 0 1 0\nbox 0 0 20000 16000\n<< end >>\n")
MIB = 1 << 20


def df_imp_19() -> DigitalCase:
    files = _stored_spm_project("input/lazy")
    views = spm_views()
    files.update(stored_block("input/lazy", "sram", {"gds": {"sram.gds": block_gds("sram")},
                                                     "lef": {"sram.lef": text(lef_text("sram"))}}))
    files["input/lazy/top.mag"] = TOP_MAG
    files.update(_stored_spm_project("input/shadow"))
    files["input/shadow/spm.mag"] = text("magic\ntech sky130A\nmagscale 1 2\ntimestamp 0\n<< end >>\n")
    files["input/shadow/top.mag"] = TOP_MAG
    files["input/big/hefesto.project"] = project_file()
    files["input/big/blocks/spm/gds/spm.gds"] = views["spm.gds"]
    files["input/big/blocks/spm/lef/spm.lef"] = views["spm.lef"]
    small = _manifest_bytes()
    padded = small[:-2] + b" " * (2 * MIB - len(small)) + b"}\n"
    generated = [{"path": "big/blocks/spm/block.json", "from": "big/blocks/spm/block.json.src", "pad_to": 2 * MIB,
                  "recipe": "the source without its final '}\\n', spaces, then '}\\n'", "sha256": sha256(padded)}]
    files["input/big/blocks/spm/block.json.src"] = small
    steps = [unit_step("block loaded on first use", {"project": "lazy", "commands": ["load top"]},
                       {"manifests_read": ["blocks/spm/block.json", "blocks/sram/block.json"],
                        "views_read": ["blocks/spm/gds/spm.gds", "blocks/spm/lef/spm.lef"],
                        "not_read": ["blocks/sram/gds/sram.gds", "blocks/sram/lef/sram.lef"]}),
             cli_step("cell file shadowed by a block", ["--project=shadow", "-c", "load shadow/top"],
                      {"diagnostics": [diag("DIGITAL-BLOCK-012", "spm.mag", "blocks/spm/block.json")]}),
             cli_step("oversized manifest", ["--project=big", "-c", "block list"],
                      {"diagnostics": [diag("DIGITAL-BLOCK-018", "1 MiB")]})]
    return hand_case("DF-IMP-19", "hand oracle", ["diagnostics", "files read"], "cli", files, steps,
                     {"lazy": "both manifests are indexed; only spm's views are read when top uses spm (Q-DIGITAL-12)",
                      "shadow": "blocks are found before the cell search path; spm.mag is ignored with a warning",
                      "big": "block.json of 2 MiB > the 1 MiB limit: spm unavailable, the project opens (Q-DIGITAL-18)"},
                     note="The 2 MiB manifest is generated by the replay harness from block.json.src (oracle "
                          "'generated'), so the repository keeps it small.", generated=generated)


# --- R1 hand cases: placement and supply -----------------------------------------------------------------------

def df_ms_01() -> DigitalCase:
    steps = [unit_step("place with orientation S", {"block_bbox_internal": [0, 0, 20000, 16000], "unit_um": UNIT_UM,
                                                    "grid_um": "0.005", "at_um": ["100", "50"], "orientation": "S"},
                       {"transform": [-1, 0, 40000, 0, -1, 26000], "bbox": [20000, 10000, 40000, 26000],
                        "instance": "u_spm"}),
             unit_step("off-grid position", {"grid_um": "0.005", "at_um": ["10.0025", "0"]},
                       {"diagnostics": [diag("DIGITAL-PLACE-001", "10.000", "10.005")], "placed": False}),
             unit_step("MACROS orientations", {"names": ["R0", "MY", "R90", "MXR90", "R180", "MX", "R270", "MYR90"]},
                       {"def": ["N", "FN", "W", "FW", "S", "FS", "E", "FE"]}),
             unit_step("default instance names", {"existing": ["u_spm", "u_spm_1"], "block": "spm"},
                       {"instance": "u_spm_2"})]
    facts = {"S": "rotation by 180: (x, y) -> (-x, -y); bbox (-20000,-16000)-(0,0); translated so its lower-left is "
                  "(100, 50) um = (20000, 10000) internal: offset (40000, 26000)",
             "grid": "10.0025 / 0.005 = 2000.5, not an integer: nearest grid positions 10.000 and 10.005"}
    return hand_case("DF-MS-01", "hand oracle (spec scenarios, transform arithmetic)", ["unit replay"], "unit",
                     _stored_spm_project("input/project"), steps, facts)


def df_ms_02() -> DigitalCase:
    steps = [unit_step("paint inside the halo", {"block": "spm", "halo_um": "2", "instance_bbox_um": [0, 0, 100, 80],
                                                 "parent_paint": {"type": "metal2", "rect_um": [101, 10, 120, 10.5]},
                                                 "connected_to_port": False, "commands": ["drc check"]},
                       {"warnings": [{"code": "DIGITAL-PLACE-003", "at_um": [101, 10, 120, 10.5]}],
                        "manifest_member": {"halo": "2"}})]
    return hand_case("DF-MS-02", "hand oracle (halo warning)", ["unit replay"], "unit",
                     _stored_spm_project("input/project"), steps,
                     {"rule": "the wire starts 1 um right of the block edge, inside the 2 um halo, on a routing layer "
                              "and unconnected: one halo warning at the wire (hook H5)"})


def pdn_entry(instance: str, vdd_net: str, gnd_net: str, vdd_pin: str, gnd_pin: str) -> str:
    escaped = re.sub(r"([\\.^$*+?()\[\]{}|])", r"\\\1", instance)
    return f"^{escaped}$ {vdd_net} {gnd_net} {vdd_pin} {gnd_pin}"


def df_ms_03() -> DigitalCase:
    steps = [unit_step("supply pin on the wrong net", {"instance": "u_spm", "map": {"VPWR": "vccd1", "VGND": "vssd1"},
                                                       "connected": {"VPWR": "vdda1", "VGND": "vssd1"}},
                       {"report": [diag("DIGITAL-PLACE-005", "u_spm/VPWR", "vdda1", "vccd1")]}),
             unit_step("shorted supplies", {"instance": "u_spm", "map": {"VPWR": "vccd1", "VGND": "vssd1"},
                                            "connected": {"VPWR": "vccd1", "VGND": "vccd1"}},
                       {"report": [diag("DIGITAL-PLACE-006", "VPWR", "VGND")]}),
             unit_step("PDN_MACRO_CONNECTIONS", {"instance": "u_spm.0", "map": {"VPWR": "vccd1", "VGND": "vssd1"}},
                       {"entries": [pdn_entry("u_spm.0", "vccd1", "vssd1", "VPWR", "VGND")]}),
             unit_step("supply map property", {"parent": "top", "instance": "u_spm", "map": {"VPWR": "vdda1",
                                                                                             "VGND": "VGND"}},
                       {"HEFESTO_BLOCK_SUPPLY": "{u_spm {VPWR vdda1}}"})]
    assert steps[2]["expect"]["entries"] == ["^u_spm\\.0$ vccd1 vssd1 VPWR VGND"]
    return hand_case("DF-MS-03", "hand oracle (spec scenarios, PDN strings)", ["unit replay", "digital-json"], "unit",
                     _stored_spm_project("input/project"), steps,
                     {"escape": "the '.' of u_spm.0 is escaped and the name anchored (Q-DIGITAL-31)",
                      "property": "only entries that differ from the default mapping are stored (VGND -> VGND is "
                                  "the default when the parent has net VGND)"})


def df_ms_11() -> DigitalCase:
    four = [pdn_entry("u_ctl", "vccd1", "vssd1", "vccd1", "vssd1"), pdn_entry("u_ctl", "vccd2", "vssd2", "vccd2", "vssd2")]
    uneven = [pdn_entry("u_two", "vccd1", "vssd1", "vccd1", "vssd1"), pdn_entry("u_two", "vccd2", "vssd1", "vccd2", "vssd1")]
    steps = [unit_step("two supply domains", {"instance": "u_ctl", "power_pins": ["vccd1", "vccd2"],
                                              "ground_pins": ["vssd1", "vssd2"], "map": "same names"},
                       {"entries": four}),
             unit_step("two power pins, one ground pin", {"instance": "u_two", "power_pins": ["vccd1", "vccd2"],
                                                          "ground_pins": ["vssd1"], "map": "same names"},
                       {"entries": uneven, "warnings": [diag("DIGITAL-PLACE-031", "u_two")]})]
    return hand_case("DF-MS-11", "hand oracle (PDN strings)", ["unit replay", "digital-json"], "unit",
                     _stored_spm_project("input/project"), steps,
                     {"pairing": "power and ground pins pair by their order; the extra power pin vccd2 pairs with the "
                                 "last ground pin vssd1 and DIGITAL-PLACE-031 names the instance (Q-DIGITAL-31)"})


# --- G1-MAGIC cases (regular capture job) ------------------------------------------------------------------------

FONTS = ["FreeSans", "FreeSerif", "FreeMono"]
MAGIC_NOTE = ("Inputs are hand-made equivalents of the spm fixture's LEF and GDS until G1-LL; re-authored on the "
              "fixture afterwards (authoring/digital_cases.py).")


def _magic(case_id: str, row: Row, body: str, files: dict, outputs: list[str], comparators: dict[str, str],
           masks: dict[str, list[str]], external: list[dict] | None = None,
           notes: list[str] | None = None) -> TclCase:
    return TclCase(id=case_id, capability=row.capability, requirements=row.requirements,
                   description=f"{row.inputs}: {row.captures}".replace("(magic) ", ""), body=body, files=files,
                   outputs=outputs, output_comparators=comparators, output_masks=masks, pdk="sky130A", fonts=FONTS,
                   driver=DRIVER, golden_area=AREA, notes=notes if notes is not None else [MAGIC_NOTE],
                   external=external or [],
                   # `lef read` prints "This action cannot be undone."; Hefesto's read is undoable (Q-LEFDEF-22).
                   stream_masks=["magic-undo-note"] if "lef read" in body else [])


# DF-IMP-16 and -17 read the committed spm fixture's final/ views (m10-digital-flow round 3, task 4.1 note).
SPM_FIXTURE_FINAL = "DIGITAL/fixtures/librelane-3.0.17/sky130A/spm/runs/fixture/final"
FIXTURE_NOTE = (f"Inputs are the spm fixture's LEF and GDS (tests/golden/{SPM_FIXTURE_FINAL}), staged as golden "
                "externals; re-authored on the fixture in round 3 (authoring/digital_cases.py).")
# A standard cell of the fixture's GDS (its subcells; the read-only flag of a subcell is probed).
SPM_SUBCELL = "sky130_fd_sc_hd__decap_3"


def fixture_view(view: str) -> dict:
    """The fixture's final/<view>/spm.<view> as an input file (input/spm.<view>)."""
    return {"source": "golden", "path": f"{SPM_FIXTURE_FINAL}/{view}/spm.{view}", "to": f"spm.{view}"}


def df_imp_16(row: Row) -> DigitalCase:
    body = "\n".join([p("drc off", "lef datestamp 100", "lef read input/spm.lef", "cellname list writeable spm",
                        "cellname list property spm LEFview", "archive writeall abstract.mag")])
    tcl = _magic("DF-IMP-16", row, body, {}, ["abstract.mag"], {"abstract.mag": "mag-backup"},
                 {"abstract.mag": ["mag-timestamp"]}, external=[fixture_view("lef")], notes=[FIXTURE_NOTE])
    return DigitalCase("DF-IMP-16", "magic-g1", "R1", "Magic `lef read spm.lef`",
                       ["mag_backup (ports, paint, properties)"], "capture", gate="G1-MAGIC", tcl=tcl,
                       outputs=[("expected/abstract.mag", "mag-backup", ["mag-timestamp"])])


def df_imp_17(row: Row) -> DigitalCase:
    body = "\n".join([p("drc off", "lef datestamp 100", "gds readonly true", "gds read input/spm.gds",
                        "lef read input/spm.lef -annotate", "cellname list writeable spm",
                        f"cellname list writeable {SPM_SUBCELL}", "cellname list property spm",
                        "archive writeall full.mag")])
    tcl = _magic("DF-IMP-17", row, body, {}, ["full.mag"], {"full.mag": "mag-backup"},
                 {"full.mag": ["mag-timestamp"]}, external=[fixture_view("gds"), fixture_view("lef")],
                 notes=[FIXTURE_NOTE])
    return DigitalCase("DF-IMP-17", "magic-g1", "R1", "Magic `gds readonly true; gds read; lef read -annotate`",
                       ["mag_backup (ports, order, properties, read-only)"], "capture", gate="G1-MAGIC", tcl=tcl,
                       outputs=[("expected/full.mag", "mag-backup", ["mag-timestamp"])])


def _wire(x1: str, y1: str, x2: str, y2: str, net: str) -> list[str]:
    return [f"box {x1}um {y1}um {x2}um {y2}um", "paint metal1", f"label {net} c metal1"]


def df_ms_12(row: Row) -> DigitalCase:
    commands = ["drc off", "lef read input/spm.lef", "load top", "box 0 0 0 0", "getcell spm", "identify u_spm",
                *_wire("-10", "76", "1", "78", "vccd1"), *_wire("-10", "2", "1", "4", "vssd1"),
                *_wire("-10", "30", "0.5", "31", "in1"), *_wire("-10", "40", "0.5", "41", "in2"),
                *_wire("99.5", "40", "110", "41", "out1"),
                "extract all", "ext2spice hierarchy on", "ext2spice blackbox on", "ext2spice format ngspice", "ext2spice top"]
    tcl = _magic("DF-MS-12", row, p(*commands), {"spm.lef": lef_text("spm")}, ["top.spice"],
                 {"top.spice": "spice-canonical"}, {"top.spice": []})
    return DigitalCase("DF-MS-12", "magic-g1", "R3", "Magic `extract all; ext2spice hierarchy on; ext2spice blackbox on` with an abstract spm",
                       ["spice_canonical"], "capture", gate="G1-MAGIC", tcl=tcl,
                       outputs=[("expected/top.spice", "spice-canonical", [])],
                       note="Captured in round 1 (G1-MAGIC); replayed against Hefesto's extraction in round 3.")


LAYOUT_SPICE = ("* DF-MS-13 layout netlist: hand-made equivalent of DF-MS-12's ext2spice output (abstract spm)\n"
                ".subckt spm VPWR VGND a b y\n.ends\n"
                ".subckt top vccd1 vssd1 in1 in2 out1\nXu_spm vccd1 vssd1 in1 in2 out1 spm\n.ends\n")
SCHEMATIC_SPICE = ("* DF-MS-13 schematic: an empty spm subcircuit with pins a and b swapped\n"
                   ".subckt spm VPWR VGND b a y\n.ends\n"
                   ".subckt top vccd1 vssd1 in1 in2 out1\nXu_spm vccd1 vssd1 in1 in2 out1 spm\n.ends\n")
NETGEN_RUN = ("# DF-MS-13 (tests/golden/DIGITAL/CASES.md); Hefesto-authored, generated by\n"
              "# tools/golden/authoring/digital_cases.py. Each command prints its Tcl return code and value.\n"
              "set code [catch {lvs {input/layout.spice top} {input/schematic.spice top} {} comp.out -blackbox -json} "
              "result]\nputs \"(1) code $code: $result\"\nexit 0\n")


def netgen_toml(row: Row) -> str:
    lines = [HEADER.rstrip("\n"), "#", "# DF-MS-13 (DIGITAL/CASES.md). Inputs only: expected/ is written by capture.py in CI",
             f"# (golden-capture.yml). Generated by tools/golden/authoring/{DRIVER}.",
             "# netgen and hefesto-cli --netgen both run input/run.tcl. The layout netlist is a hand-made equivalent",
             "# of DF-MS-12's ext2spice output until that capture is committed (G1-MAGIC).", "",
             "schema = 1", 'id = "DF-MS-13"', f'area = "{AREA}"', f"capability = {json.dumps(row.capability)}",
             f"requirements = {json.dumps(row.requirements)}", 'tool = "netgen"',
             'description = "netgen lvs -blackbox of a top with an abstract spm against a schematic whose empty spm '
             'subcircuit has pins a and b swapped; comp.out, comp.json and the console."', 'provenance = "hefesto"', "",
             "[reference]", 'script = "input/run.tcl"', "", "[hefesto]",
             'args = ["--netgen", "--no-log", "{input}/run.tcl"]', 'requires_commands = ["lvs"]']
    blocks = [("stdout.txt", "stdout", "bytes", "['regex:compiled on [^\\n]*']"), ("stderr.txt", "stderr", "bytes", "[]"),
              ("exitcode.txt", "exitcode", "bytes", "[]"), ("comp.out", "comp.out", "lvs-canonical", "[]"),
              ("comp.json", "comp.json", "lvs-canonical", "[]")]
    text_ = "\n".join(lines) + "\n"
    for name, source, comparator, masks in blocks:
        text_ += (f'\n[[outputs]]\nname = "{name}"\nsource = "{source}"\ncomparator = "{comparator}"\n'
                  f"masks = {masks}\n")
    return text_


def df_ms_13(row: Row) -> DigitalCase:
    files = {"input/layout.spice": text(LAYOUT_SPICE), "input/schematic.spice": text(SCHEMATIC_SPICE),
             "input/run.tcl": text(NETGEN_RUN)}
    return DigitalCase("DF-MS-13", "magic-g1", "R3", "netgen `lvs -blackbox`", ["lvs_canonical"], "capture",
                       gate="G1-MAGIC", files=files, netgen=netgen_toml(row),
                       outputs=[("expected/comp.out", "lvs-canonical", []), ("expected/comp.json", "lvs-canonical", [])],
                       note="Captured in round 1 (G1-MAGIC); replayed against Hefesto's black-box LVS in round 3.")


def df_ms_14(row: Row) -> DigitalCase:
    commands = ["drc off", "lef datestamp 100", "load ldo",
                "box 3um 2um 17um 8um", "paint metal2", "box 0um 0um 20um 10um", "paint li1"]
    ports = (("VDD", "0", "8", "2", "10", "power", "inout"), ("VSS", "0", "0", "2", "2", "ground", "inout"),
             ("vref", "0", "4", "1", "5", "signal", "input"), ("vout", "19", "4", "20", "5", "signal", "output"))
    for index, (name, x1, y1, x2, y2, use, direction) in enumerate(ports, 1):
        commands += [f"box {x1}um {y1}um {x2}um {y2}um", "paint metal1", f"label {name} c metal1",
                     f"port make {index}", f"port use {use}", f"port class {direction}"]
    commands += ["save ldo", "lef write ldo -hide"]
    tcl = _magic("DF-MS-14", row, p(*commands), {}, ["ldo.lef"], {"ldo.lef": "lef-text"}, {"ldo.lef": []})
    return DigitalCase("DF-MS-14", "magic-g1", "R3", "Magic `lef write ldo -hide`", ["lefdef_text"], "capture",
                       gate="G1-MAGIC", tcl=tcl, outputs=[("expected/ldo.lef", "lef-text", [])],
                       note="The ldo cell is built by the script (a hand-made stand-in for DF-MS-07's cell); captured "
                            "in round 1, replayed against Hefesto's macro export in round 3.")


FAKE = "fake librelane (tools/golden/fake_librelane/, task 6.4)"


# --- R2 DF-RUN cases: the fake librelane (tools/golden/fake_librelane/, task 6.4) -------------------------------

RUN_PDK_HASH = "8afc8346a57fe1ab7934ba5a6056ea8b43078e71"  # LibreLane 3.0.17's pdk_hashes.yaml sky130 entry
RUN_CONFIG = jdump({"DESIGN_NAME": "spm", "VERILOG_FILES": "dir::src/*.v", "CLOCK_PORT": "clk", "CLOCK_PERIOD": 10},
                   indent=4)
RUN_SPM_V = text("module spm(input clk, input a, output y);\nendmodule\n")
RUN_INSTALL = "flow install add fake native {fake} -env FAKE_LIBRELANE_SCENARIO={work}/scenario.json"
RUN_PDK_ARG = "--pdk-root={work}/pdks"
RUN_NOTE = ("Replayed through hefesto-cli against tools/golden/fake_librelane/ (scenario.json); HOME stays in the "
            "scratch copy, so the registered installation lives there.")


def run_store(hash_: str = RUN_PDK_HASH) -> dict[str, bytes]:
    """sky130A enabled in a ciel layout under input/pdks (what the PDK manager reads)."""
    variant = f"input/pdks/ciel/sky130/versions/{hash_}/sky130A"
    return {"input/pdks/ciel/sky130/current": text(hash_ + "\n"),
            f"{variant}/libs.tech/magic/sky130A.tech": text("tech sky130A (DF fixture)\n"),
            f"{variant}/libs.ref/sky130_fd_sc_hd/lef/sky130_fd_sc_hd.lef": text("VERSION 5.7 ;\n")}


def run_design(scenario: dict, prefix: str = "input/design") -> dict[str, bytes]:
    return {f"{prefix}/config.json": RUN_CONFIG, f"{prefix}/src/spm.v": RUN_SPM_V,
            "input/scenario.json": jdump(scenario), **run_store()}


def flow_run(tag: str, *options: str) -> list[str]:
    return [RUN_PDK_ARG, "--flow-run", "design", "--allow-external-flow", "-tag", tag, *options]


def install_step(expect: dict | None = None) -> dict:
    return cli_step("register the fake installation", ["-c", RUN_INSTALL], expect or {"exit": 0})


def run_case(case_id: str, replay: str, files: dict[str, bytes], steps: list[dict], facts: dict, *,
             reference: str = FAKE, comparators: list[str] | None = None, note: str = RUN_NOTE,
             requires: list[str] | None = None) -> DigitalCase:
    value = {"schema": 1, "id": case_id, "steps": steps, "facts": facts}
    all_files = {**files, "expected/hand/oracle.json": jdump(value)}
    return DigitalCase(case_id, "fake-r2", "R2", reference, comparators or ["digital-json", "diagnostics"], replay,
                       note=note, requires_commands=requires or ["flow"], files=all_files,
                       outputs=[("expected/hand/oracle.json", "digital-json", [])])


def record_subset(status: str, exit_status: int) -> dict:
    return {"hefesto_run": 1, "status": status, "exit_status": exit_status,
            "installation": {"executable": "{fake}", "mode": "native", "version": "3.0.17"},
            "pdk": {"variant": "sky130A", "store_commit": RUN_PDK_HASH, "root": "{work}/pdks"}}


def df_run_01() -> DigitalCase:
    files = {**run_design({"version": "3.0.17"}), "input/scenario-untested.json": jdump({"version": "3.1.0"})}
    untested = "flow install add newer native {fake} -env FAKE_LIBRELANE_SCENARIO={work}/scenario-untested.json"
    steps = [cli_step("register and list", ["-c", RUN_INSTALL + "; puts [flow install list]"],
                      {"exit": 0, "output": ["name fake mode native target {fake} version 3.0.17 tested 1"]}),
             cli_step("an untested version is recorded with a warning", ["-c", untested],
                      {"exit": 0, "diagnostics": [diag("DIGITAL-RUN-003", "3.1.0", "3.0.17")]}),
             unit_step("the first run asks once per installation and version",
                       {"test": "Untested version"}, {"asked": ["DIGITAL-RUN-003"], "asked_again": []})]
    facts = {"version": "the trimmed --bare-version output (3.0.17\\n -> 3.0.17)",
             "tested set": "exact list {3.0.17} compiled in (Q-DIGITAL-19)"}
    return run_case("DF-RUN-01", "cli", files, steps, facts)


def df_run_05() -> DigitalCase:
    files = {**run_design({"steps": 2, "step_delay": 0.01}),
             "input/pdk_hashes.yaml": text("sky130: 0fe599b2afb6708d281543108caf8310912f54af\n")}
    install = RUN_INSTALL + " -pdk-hashes {work}/pdk_hashes.yaml"
    steps = [cli_step("register with pdk_hashes.yaml", ["-c", install], {"exit": 0}),
             cli_step("launch: the mismatch is shown and recorded", flow_run("RUN_PDK"),
                      {"exit": 0, "diagnostics": [diag("DIGITAL-RUN-012", "0fe599b2", RUN_PDK_HASH[:8])],
                       "json_subset": {"design/runs/RUN_PDK/hefesto-run.json": {
                           "pdk": {"store_commit": RUN_PDK_HASH,
                                   "expected_commit": "0fe599b2afb6708d281543108caf8310912f54af"}}}}),
             unit_step("the desktop asks before launching", {"test": "PDK version mismatch"},
                       {"declined": "DIGITAL-RUN-005, no process"})]
    facts = {"headless": "--allow-external-flow confirms the warning, which is printed (Q-DIGITAL-68)",
             "both commits": "store commit and the commit LibreLane expects, in hefesto-run.json"}
    return run_case("DF-RUN-05", "cli", files, steps, facts)


def df_run_06() -> DigitalCase:
    steps = [install_step(),
             cli_step("launch", flow_run("RUN_2026-11-06_14-03-09"),
                      {"exit": 0, "json_subset": {"design/runs/RUN_2026-11-06_14-03-09/fake-argv.json": {
                          "argv": ["--manual-pdk", "--pdk-root", "{work}/pdks", "--pdk", "sky130A", "--run-tag",
                                   "RUN_2026-11-06_14-03-09", "{work}/design/config.json"],
                          "cwd": "{work}/design", "PDK_ROOT": "{work}/pdks", "PDK": "sky130A"}}}),
             cli_step("same tag again: collision suffix", flow_run("RUN_2026-11-06_14-03-09"),
                      {"exit": 0, "json_subset": {"design/runs/RUN_2026-11-06_14-03-09_2/fake-argv.json": {
                          "cwd": "{work}/design"}}}),
             unit_step("tag from the injected clock", {"test": "Argument vector for a native run; Tag collision"},
                       {"tag": "RUN_2026-11-06_14-03-09", "collision": "RUN_2026-11-06_14-03-09_2"})]
    facts = {"argument vector": "<exe> --manual-pdk --pdk-root <root> --pdk <variant> [--scl] --run-tag <tag> <config>",
             "working directory": "the design directory", "environment": "login environment + PDK_ROOT, PDK"}
    return run_case("DF-RUN-06", "cli", run_design({"steps": 1, "step_delay": 0}), steps, facts)


def df_run_07() -> DigitalCase:
    files = {**run_design({"steps": 4, "step_delay": 0.01, "fail_at": 3}),
             "input/scenario-resume.json": jdump({"steps": 4, "step_delay": 0.01})}
    resume_install = "flow install add fake native {fake} -env FAKE_LIBRELANE_SCENARIO={work}/scenario-resume.json"
    steps = [install_step(),
             cli_step("first run stops at step 3", flow_run("RUN_R"), {"exit": 10}),
             cli_step("switch the fake to a scenario that completes", ["-c", resume_install], {"exit": 0}),
             cli_step("resume with the existing tag",
                      [RUN_PDK_ARG, "--flow-run", "design", "--allow-external-flow", "-resume", "RUN_R"],
                      {"exit": 0, "diagnostics": [diag("DIGITAL-RUN-012", "run RUN_R succeeded")],
                       "absent": ["design/runs/RUN_R_2"],
                       "json_subset": {"design/runs/RUN_R/fake-argv.json": {
                           "argv": ["--manual-pdk", "--pdk-root", "{work}/pdks", "--pdk", "sky130A", "--run-tag",
                                    "RUN_R", "{work}/design/config.json"]}}})]
    facts = {"resume": "--run-tag <existing tag>; LibreLane continues after the last step with state_out.json",
             "no new directory": "runs/ keeps RUN_R only"}
    return run_case("DF-RUN-07", "cli", files, steps, facts)


def df_run_08() -> DigitalCase:
    steps = [install_step(),
             cli_step("run six steps slowly", flow_run("RUN_P"),
                      {"exit": 0, "diagnostics": [diag("DIGITAL-RUN-012", "step 1 Verilator.Lint"),
                                                  diag("DIGITAL-RUN-012", "run RUN_P succeeded")]}),
             cli_step("status after the end", ["-c", "puts [flow status {work}/design/runs/RUN_P]"],
                      {"exit": 0, "output": ["status succeeded step Yosys.Synthesis ordinal 6 finished 6 total 80 "
                                             "fraction 0.075 exit 0"]})]
    facts = {"fraction": "6 step directories with state_out.json / 80 Classic steps = 0.075",
             "step naming": "<NN>-<slug>, NN padded to the digits of the step count"}
    return run_case("DF-RUN-08", "cli", run_design({"steps": 6, "step_delay": 0.6}), steps, facts)


def df_run_09() -> DigitalCase:
    files = {**run_design({"steps": 2, "step_delay": 0}),
             "input/s-errors.json": jdump({"steps": 2, "step_delay": 0, "exit": 1, "deferred_error": True}),
             "input/s-failed.json": jdump({"steps": 3, "step_delay": 0, "fail_at": 2})}
    reinstall = "flow install add fake native {fake} -env FAKE_LIBRELANE_SCENARIO={work}/%s"
    steps = [install_step(),
             cli_step("exit 0 with final/: succeeded", flow_run("RUN_OK"),
                      {"exit": 0, "json_subset": {"design/runs/RUN_OK/hefesto-run.json": record_subset("succeeded", 0)}}),
             cli_step("deferred error", ["-c", reinstall % "s-errors.json"], {"exit": 0}),
             cli_step("exit 1 with final/ and error.log: completed with errors", flow_run("RUN_ERR"),
                      {"exit": 10, "json_subset": {"design/runs/RUN_ERR/hefesto-run.json":
                                                   record_subset("completed with errors", 1)}}),
             cli_step("failing run", ["-c", reinstall % "s-failed.json"], {"exit": 0}),
             cli_step("exit 1 without final/: failed", flow_run("RUN_FAIL"),
                      {"exit": 10, "json_subset": {"design/runs/RUN_FAIL/hefesto-run.json": record_subset("failed", 1)}})]
    facts = {"rule": "Q-DIGITAL-27: structural, no message text matched"}
    return run_case("DF-RUN-09", "cli", files, steps, facts)


def df_run_10() -> DigitalCase:
    steps = [unit_step("cancel a run that ignores interrupt and termination", {"test": "Cancel during routing"},
                       {"signals": [["interrupt", 0], ["terminate", 10000], ["kill", 20000]], "status": "cancelled",
                        "run directory": "kept"}),
             unit_step("the same sequence on a real process group", {"test": "POSIX host: the cancellation sequence "
                                                                              "on a real group"},
                       {"signals": ["interrupt", "terminate"], "exit": 143})]
    facts = {"schedule": "interrupt, 10 s, terminate, 10 s, kill, to the process group (Q-DIGITAL-26)",
             "fake": "scenario {\"hang_at\": n, \"signals\": {\"SIGINT\": \"ignore\", \"SIGTERM\": \"ignore\"}} logs "
                     "each signal with a timestamp in fake-events.jsonl"}
    return run_case("DF-RUN-10", "unit", run_design({"steps": 50, "hang_at": 44,
                                                     "signals": {"SIGINT": "ignore", "SIGTERM": "ignore"}}),
                    steps, facts)


def df_run_11() -> DigitalCase:
    files = {**run_design({}), "input/design/runs/RUN_a/flow.log": text("a\n"),
             "input/design/runs/RUN_b/flow.log": text("b\n"), "input/design/runs/RUN_c/flow.log": text("c\n"),
             "expected/hand/digital.json": jdump({"kept": ["RUN_a"], "labels": {"RUN_a": "baseline"}})}
    steps = [cli_step("label and keep", ["-c", "flow label {work}/design/runs/RUN_a baseline; "
                                               "flow keep {work}/design/runs/RUN_a"],
                      {"exit": 0, "json": {"design/.hefesto/digital.json": {"expected": "expected/hand/digital.json",
                                                                             "comparator": "digital-json"}},
                       "files": {"design/runs/RUN_a/flow.log": {"sha256": sha256(text("a\n")), "bytes": 2}}}),
             cli_step("delete without confirmation", ["-c", "flow delete {work}/design/runs/RUN_b"],
                      {"exit": 1, "diagnostics": [diag("CMD-USAGE-001", "nothing was deleted")]}),
             cli_step("delete confirmed", ["-c", "flow delete {work}/design/runs/RUN_b -yes"],
                      {"exit": 0, "absent": ["design/runs/RUN_b"]}),
             cli_step("clean up runs older than 0 days, confirmed", ["-c", "puts [flow cleanup {work}/design 0 -yes]"],
                      {"exit": 0, "output": ["deleted RUN_c proposed {}"], "absent": ["design/runs/RUN_c"],
                       "files": {"design/runs/RUN_a/flow.log": {"sha256": sha256(text("a\n")), "bytes": 2}}}),
             unit_step("second run on the same design", {"test": "Second run on the same design"},
                       {"diagnostic": "DIGITAL-RUN-006 naming the active run"})]
    facts = {"labels": "in .hefesto/digital.json, sorted keys, two spaces; nothing in runs/<tag>/ changes",
             "confirmation": "-yes or the prompt; headless without -yes deletes nothing"}
    return run_case("DF-RUN-11", "cli", files, steps, facts)


def df_run_12() -> DigitalCase:
    files = run_design({"steps": 1, "step_delay": 0})
    record = {"argv": [], "config": {"path": "{work}/design/config.json", "sha256": sha256(RUN_CONFIG)},
              "ended": "2026-11-06T14:10:00+00:00", "exit_status": 0, "hefesto_run": 1, "hefesto_version": "0.0.1",
              "inputs": {"src/spm.v": "a1" + "0" * 62},
              "installation": {"executable": "fake", "mode": "native", "version": "3.0.17"},
              "pdk": {"expected_commit": None, "family": "sky130", "root": "pdks", "scl": "",
                      "store_commit": RUN_PDK_HASH, "variant": "sky130A"},
              "skipped": [], "started": "2026-11-06T14:03:09+00:00", "status": "succeeded", "tag": "RUN_OLD"}
    files["input/design/runs/RUN_OLD/hefesto-run.json"] = jdump(record)
    steps = [install_step(),
             cli_step("rerun with the same settings", flow_run("RUN_NEW", "-rerun", "RUN_OLD"),
                      {"exit": 0, "diagnostics": [diag("DIGITAL-RUN-012", "input src/spm.v changed")],
                       "json_subset": {"design/runs/RUN_NEW/hefesto-run.json": {
                           "inputs": {"src/spm.v": sha256(RUN_SPM_V)}, "status": "succeeded"}}}),
             unit_step("the desktop asks first", {"test": "Rerun after an input changed"},
                       {"declined": "DIGITAL-RUN-011 listing the change, no process"})]
    facts = {"inputs": "dir::src/*.v expands to src/spm.v (Q-DIGITAL-35); its SHA-256 differs from the record"}
    return run_case("DF-RUN-12", "cli", files, steps, facts)


def df_run_13() -> DigitalCase:
    steps = [install_step(),
             cli_step("headless without --allow-external-flow",
                      [RUN_PDK_ARG, "--flow-run", "design", "-tag", "RUN_X"],
                      {"exit": 1, "diagnostics": [diag("DIGITAL-RUN-009", "--allow-external-flow")],
                       "absent": ["design/runs", "design/.hefesto"]}),
             cli_step("a command-line run with nobody to ask for consent",
                      [RUN_PDK_ARG, "-c", "flow run {work}/design"],
                      {"exit": 1, "diagnostics": [diag("DIGITAL-RUN-007", "your permissions")],
                       "absent": ["design/runs"]}),
             unit_step("first run asks for consent; agent needs approval; root refused",
                       {"test": "First run asks for consent; Agent starts a run; Running as root is refused"},
                       {"codes": ["DIGITAL-RUN-007", "DIGITAL-RUN-007", "DIGITAL-RUN-008"]})]
    facts = {"consent": "per (installation version, canonical design path) in user settings (Q-DIGITAL-22)",
             "headless": "only with --allow-external-flow"}
    return run_case("DF-RUN-13", "cli", run_design({"steps": 1}), steps, facts)


def df_run_unit(case_id: str, test: str, expect: dict, facts: dict) -> DigitalCase:
    return run_case(case_id, "unit", {}, [unit_step(test, {"test": test}, expect)], facts,
                    note="Replayed by the RUN unit tests (tests/unit/digital/run/).")


def df_run_config(case_id: str, files: dict[str, bytes], steps: list[dict], facts: dict) -> DigitalCase:
    return run_case(case_id, "cli", files, steps, facts, requires=["flow"],
                    note="Configuration case: replays the CONFIG workstream's `flow design|config|macro` commands.")


def df_run_02() -> DigitalCase:
    expected = text('{\n    "DESIGN_NAME": "counter",\n    "VERILOG_FILES": [\n        "dir::src/counter.v"\n    ],\n'
                    '    "CLOCK_PORT": "clk",\n    "CLOCK_PERIOD": 10\n}\n')
    steps = [cli_step("new flow design", ["-c", "flow design new {work}/counter -verilog src/counter.v -clock-port clk "
                                                "-clock-period 10"],
                      {"exit": 0, "files": {"counter/config.json": {"sha256": sha256(expected), "bytes": len(expected)}}})]
    return df_run_config("DF-RUN-02", {"input/.keep": b"", "expected/hand/config.json": expected}, steps,
                         {"text": "four keys, VERILOG_FILES with dir::, JSON four spaces, one LF (Q-DIGITAL-8)"})


def df_run_03() -> DigitalCase:
    source = (REPO / FIXTURE_RUNS / "spm" / "config.yaml").read_bytes()
    edited = source.replace(b"  FP_CORE_UTIL: 45\n", b"  FP_CORE_UTIL: 40\n", 1)
    steps = [cli_step("edit one key", ["-c", "flow config set pdk::sky130*.FP_CORE_UTIL 40 -config {work}/spm/config.yaml"],
                      {"exit": 0, "files": {"spm/config.yaml": {"sha256": sha256(edited), "bytes": len(edited)}}})]
    return df_run_config("DF-RUN-03", {"input/spm/config.yaml": source, "expected/hand/config.yaml": edited}, steps,
                         {"diff": "one value 45 -> 40; dir:: values, the pdk::/scl:: sections and comments unchanged"})


def df_run_04() -> DigitalCase:
    # The command prints the entry's value; the stored spm block also has a lib view (the scenario's block has
    # GDS and LEF only), so the output is checked up to the lef field and config.json by subset.
    entry = ('{"instances": {"u_spm": {"location": [10, 20], "orientation": "N"}}, '
             '"gds": ["dir::blocks/spm/gds/spm.gds"], "lef": ["dir::blocks/spm/lef/spm.lef"]')
    stored = {"MACROS": {"spm": {"instances": {"u_spm": {"location": [10, 20], "orientation": "N"}},
                                 "gds": ["dir::blocks/spm/gds/spm.gds"], "lef": ["dir::blocks/spm/lef/spm.lef"]}}}
    steps = [cli_step("add the block to MACROS",
                      ["--project=top", "-c", "puts [flow macro add spm u_spm 10 20 N -design top]"],
                      {"exit": 0, "output": [entry], "json_subset": {"top/config.json": stored}})]
    files = {"input/top/config.json": jdump({"DESIGN_NAME": "top"}, indent=4),
             **_stored_spm_project("input/top")}
    return df_run_config("DF-RUN-04", files, steps, {"entry": "the spec scenario 'Add a block to MACROS'"})


RUN_CASES = {
    "DF-RUN-01": df_run_01, "DF-RUN-02": df_run_02, "DF-RUN-03": df_run_03, "DF-RUN-04": df_run_04,
    "DF-RUN-05": df_run_05, "DF-RUN-06": df_run_06, "DF-RUN-07": df_run_07, "DF-RUN-08": df_run_08,
    "DF-RUN-09": df_run_09, "DF-RUN-10": df_run_10, "DF-RUN-11": df_run_11, "DF-RUN-12": df_run_12,
    "DF-RUN-13": df_run_13,
    "DF-RUN-14": lambda: df_run_unit("DF-RUN-14", "Run requested on iPad",
                                     {"diagnostic": "DIGITAL-RUN-001", "written": []},
                                     {"platform": "iPadOS flag on the desktop build (Q-DIGITAL-1)"}),
    "DF-RUN-16": lambda: df_run_unit("DF-RUN-16", "Login environment from env -0, fallback with DIGITAL-RUN-024",
                                     {"PATH": "/nix/var/nix/profiles/default/bin:/usr/bin",
                                      "hang": "DIGITAL-RUN-024 after 10 s (injected pacer)"},
                                     {"shell": "<shell> -l -c 'env -0', empty standard input, 10 s (Q-DIGITAL-24)"}),
    "DF-RUN-17": lambda: df_run_unit("DF-RUN-17", "Detached run re-attached by PID and start time",
                                     {"alive": "re-attached, running", "pid reused": "ended, not attached"},
                                     {"record": "process.json: pid, pgid, start time (Q-DIGITAL-23); also the POSIX "
                                                "host test 'POSIX host: re-attach by PID and start time, PID-reuse "
                                                "guard'"}),
}


# --- R3 hand cases: results and mixed signal (m10-digital-flow round 2, results-mixed workstream) ---------------
#
# ``hand-r3``: the DF-RES and DF-MS oracles authored when R3 merged into R2 (design D1; G1-LL met by the capture PR
# #176). ``cli`` steps run hefesto-cli --flow-results or --macro-export; the fixture run is read in place
# (``{repo}`` in the step arguments, read-only) and stdout is checked with ``expect.output``. ``unit`` steps are
# checked by the tests of tests/unit/digital/results/ and tests/unit/digital/mixed/ named in ``facts.unit_test``.
# These entries take precedence over their PLANNED rows (all_cases looks in HAND first).

STATUSES += ("hand-r3",)  # noqa: PLW0603 (module constant extended by the R3 section)
SPM_RUN = "{repo}/" + FIXTURE_RUNS + "/spm/runs/fixture"
R3_NOTE = "Hand oracle derived from the committed LibreLane 3.0.17 spm fixture and the spec grammars (R3 in R2)."
SPLIT = "-" * 40
SPM_SIGNOFF = (("magic__drc_error__count", "0"), ("klayout__drc_error__count", "0"), ("route__drc_errors", "0"),
               ("magic__illegal_overlap__count", "0"), ("design__lvs_error__count", "0"),
               ("route__antenna_violation__count", "0"), ("design__xor_difference__count", "0"),
               ("design__power_grid_violation__count", "0"), ("design__critical_disconnected_pin__count", "0"),
               ("timing__setup_vio__count", "0"), ("timing__hold_vio__count", "0"),
               ("design__max_slew_violation__count", "0"), ("design__max_cap_violation__count", "0"),
               ("timing__setup__ws", "3.590931209580248"), ("timing__hold__ws", "0.2531265546592231"))


def r3_case(case_id: str, reference: str, comparators: list[str], replay: str, steps: list[dict], facts: dict, *,
            files: dict[str, bytes] | None = None, gate: str = "", note: str = R3_NOTE,
            requires: list[str] | None = None) -> DigitalCase:
    files = dict(files or {})
    if replay == "cli" and not any(path.startswith("input/") for path in files):
        # The harness copies input/; these cases read the committed fixture run in place.
        files["input/FIXTURE.txt"] = text(f"{FIXTURE_RUNS}/spm/runs/fixture is read in place (read-only).\n")
    all_files = {**files, "expected/hand/oracle.json": oracle(case_id, steps, facts)}
    return DigitalCase(case_id, "hand-r3", "R3", reference, comparators, replay, gate=gate, note=note,
                       requires_commands=requires or [], files=all_files,
                       outputs=[("expected/hand/oracle.json", "digital-json", [])])


def df_res_01() -> DigitalCase:
    out = ['"tag": "fixture"', '"status": "succeeded"', '"design": "spm"', '"librelane_version": "3.0.17"',
           '"version_source": "resolved.json"', '"pdk": "sky130A"', '"scl": "sky130_fd_sc_hd"', '"has_record": false',
           '"has_final": true', '"warning_lines": 32', '"error_lines": 0', '"metrics_source": "final/metrics.json"',
           '"metrics": 301', '"steps": 76', '"path": "64-magic-drc/reports/drc.magic.rpt"',
           '"path": "70-netgen-lvs/reports/lvs.netgen.json"', '"diagnostics": []']
    steps = [cli_step("summary of a run started outside Hefesto", ["--flow-results", SPM_RUN, "--json"],
                      {"exit": 0, "output": out})]
    facts = {"record": "the fixture has no hefesto-run.json (a `librelane config.yaml` run): status from its folder, "
                       "final/metrics.json and an empty error.log give succeeded (Q-DIGITAL-73, -67)",
             "version": "resolved.json meta.librelane_version = 3.0.17 (Q-DIGITAL-77)",
             "design": "resolved.json DESIGN_NAME spm, PDK sky130A, STD_CELL_LIBRARY sky130_fd_sc_hd",
             "counts": "warning.log 32 lines, error.log empty; final/metrics.json 301 members; 76 step directories",
             "unit_test": "summary_test.cpp 'Run started from the command line', 'LibreLane version from resolved.json'"}
    return r3_case("DF-RES-01", "the captured LibreLane spm run (resolved.json, final/metrics.json)", ["stdout text"],
                   "cli", steps, facts, gate="G1-LL")


def df_res_02() -> DigitalCase:
    metrics = {"timing__setup__ws": 2.1, "timing__setup__ws__corner:nom_tt_025C_1v80": 3.4,
               "timing__setup__ws__corner:max_ss_100C_1v60": 2.1}
    steps = [unit_step("corner-qualified metric", {"metrics_json": metrics},
                       {"group": "timing", "row": {"base": "setup__ws", "aggregate": "2.1",
                                                   "columns": {"nom_tt_025C_1v80": "3.4", "max_ss_100C_1v60": "2.1"}}}),
             unit_step("source-text precision and other", {"metrics_text": '{"power__total": 0.0014847362181171775, '
                                                                           '"x": 1.50, "w__v": NaN}'},
                       {"texts": {"power__total": "0.0014847362181171775", "x": "1.50", "w__v": "NaN"},
                        "last_group": "other", "diagnostics": []})]
    facts = {"split": "names split at each '__'; 'corner:<value>' is a dimension", "precision": "source text, no rounding",
             "nan": "Python's NaN/Infinity constants are numbers without a value (Q-DIGITAL-80)",
             "unit_test": "summary_test.cpp 'Corner-qualified metric', 'Metric names, source-text precision and the "
                          "other category (DF-RES-02)', 'Non-finite metric value'"}
    return r3_case("DF-RES-02", "spec scenario values and the captured metrics.json member names", ["digital-json"],
                   "unit", steps, facts, gate="G1-LL")


def df_res_03() -> DigitalCase:
    steps = [unit_step("hold violation", {"metrics_json": {"timing__hold__ws": -0.05, "timing__hold_vio__count": 3}},
                       {"fail": ["timing__hold__ws", "timing__hold_vio__count"]}),
             unit_step("missing KLayout metric", {"metrics_json": {"magic__drc_error__count": 0}},
                       {"not available": ["klayout__drc_error__count"], "pass": ["magic__drc_error__count"]}),
             unit_step("per-design gate", {"digital_json": {"gates": [{"metric": "timing__setup__ws", "fails_when": "<",
                                                                       "threshold": 0.5}]},
                                           "metrics_json": {"timing__setup__ws": 0.3}},
                       {"rows": [{"metric": "timing__setup__ws", "state": "fail", "value": "0.3"}]})]
    facts = {"absent": "an absent metric is 'not available', never pass", "gates": "digital.json `gates` replaces the "
             "default table (Q-DIGITAL-79)", "unit_test": "summary_test.cpp 'Hold violation fails the gate', 'Missing "
             "metric', 'Per-design gate'"}
    return r3_case("DF-RES-03", "spec scenarios", ["digital-json"], "unit", steps, facts, gate="G1-LL")


def df_res_04() -> DigitalCase:
    steps = [unit_step("300 MiB flow.log", {"bytes": 300 * MIB, "line_bytes": 64, "page": [4911104, 3]},
                       {"paged": True, "lines": 4915200, "first_line_number": 4911105, "index_bytes_below": 65536,
                        "warning_lines": [1000001, 2000001]})]
    facts = {"paged": "files above 64 MiB are paged; one 8-byte offset every 4,096 lines (design D10)",
             "memory": "index of 4,915,200 / 4,096 = 1,200 offsets = 9,600 bytes; the unit test prints it (peak memory)",
             "unit_test": "log_compare_test.cpp 'Large log'"}
    return r3_case("DF-RES-04", "synthetic 300 MiB log (generated in the unit test)", ["digital-json"], "unit", steps,
                   facts)


def df_res_05() -> DigitalCase:
    steps = [unit_step("open final layout", {"run": "spm fixture final/gds/spm.gds", "pdk": "sky130A"},
                       {"top": "spm", "read_only": True}),
             unit_step("run without final/", {"run": "flow.log only"}, {"diagnostics": [diag("DIGITAL-RESULT-001")]})]
    facts = {"choice": "final/gds/ holds one file, spm.gds: it is opened read-only and closed without saving",
             "unit_test": "summary_test.cpp 'Open final layout', 'No final layout to open (DF-RES-05)'"}
    return r3_case("DF-RES-05", "the captured spm run's final/gds/spm.gds", ["digital-json"], "unit", steps, facts,
                   gate="G1-LL")


def _report_case(case_id: str, reference: str, steps: list[dict], facts: dict, gate: str = "") -> DigitalCase:
    return r3_case(case_id, reference, ["digital-json"], "unit", steps, facts, gate=gate)


def df_res_06() -> DigitalCase:
    text_ = "\n".join(["spm", SPLIT, "[INFO] interleaved", "Metal1 spacing < 0.14um (met1.2)", SPLIT,
                       " 1.000um 2.000um 1.140um 3.000um", "", " 1.000um 2.000um 1.140um 3.000um", "[INFO] x",
                       " 5.000um 5.000um 5.500um 5.500um", SPLIT, "Local interconnect width < 0.17um", SPLIT,
                       " 0.000um 0.000um 0.100um 0.100um", SPLIT, "[INFO] COUNT: 4",
                       "[INFO] Should be divided by 3 or 4", "", ""])
    steps = [unit_step("two rules, duplicates, [INFO] lines", {"report": text_},
                       {"violations": [{"category": "met1.2", "box_um": ["1.000", "2.000", "1.140", "3.000"],
                                        "multiplicity": 2},
                                       {"category": "met1.2", "box_um": ["5.000", "5.000", "5.500", "5.500"],
                                        "multiplicity": 1},
                                       {"category": "Local interconnect width < 0.17um",
                                        "box_um": ["0.000", "0.000", "0.100", "0.100"], "multiplicity": 1}],
                        "diagnostics": []}),
             unit_step("captured spm report", {"report": "64-magic-drc/reports/drc.magic.rpt"},
                       {"cell": "spm", "violations": []})]
    facts = {"duplicates": "identical boxes of one rule are shown once with a count (Q-DIGITAL-4)",
             "rule id": "the '(layer.rule)' group, else the why-text",
             "unit_test": "reports_test.cpp 'Parse one rule block', 'Magic DRC report: two rules, duplicate boxes and "
                          "interleaved [INFO] lines (DF-RES-06)'"}
    return _report_case("DF-RES-06", "hand-made drc.magic.rpt (spec grammar) and the captured clean report", steps,
                        facts)


def df_res_07() -> DigitalCase:
    text_ = ("violation type: Short\nsrcs: n1 n2\nbbox = (1, 2) - (3, 4) on Layer met1\n\n"
             "violation type: Metal Spacing\nsrcs: n3\nbbox = (0.5, 0.5) - (0.6, 0.6) on Layer met3\n"
             "violation type: Short\nsrcs: n4 n5\nbbox = (1, 2) - on Layer met1\n")
    steps = [unit_step("short, spacing and a truncated record", {"report": text_},
                       {"violations": [{"category": "Short", "layer": "met1", "description": "n1 n2",
                                        "box_um": ["1", "2", "3", "4"]},
                                       {"category": "Metal Spacing", "layer": "met3", "description": "n3",
                                        "box_um": ["0.5", "0.5", "0.6", "0.6"]}],
                        "diagnostics": [diag("DIGITAL-RESULT-001", "line 10")]}),
             unit_step("report location", {"run": "44-openroad-detailedrouting/spm.drc"},
                       {"listed": True, "kind": "openroad_drc"})]
    facts = {"line": "line 10 is the third record's bbox line (empty line 4 skipped after trimming)",
             "location": "LibreLane 3.0.17 writes <design>.drc in the step directory; the fixture's spm.drc was pruned "
                         "(PRUNED.txt), so the records are hand-made",
             "unit_test": "reports_test.cpp 'Short between two nets (verify against OpenROAD)', 'OpenROAD .drc: a "
                          "truncated record stops with its line number (DF-RES-07)'; summary_test.cpp 'The "
                          "detailed-routing .drc in the step directory is listed'"}
    return _report_case("DF-RES-07", "hand-made report files (the captured spm.drc is pruned)", steps, facts)


def df_res_08() -> DigitalCase:
    steps = [unit_step("polygon item", {"category": "'met1.2'", "value": "polygon: (10,20;10.14,20;10.14,21;10,21)"},
                       {"category": "met1.2", "points_um": [["10", "20"], ["10.14", "20"], ["10.14", "21"],
                                                            ["10", "21"]]}),
             unit_step("box, edge-pair and text values", {"values": ["box: (1,2;3,4)", "edge-pair: (0,0;1,0)/(0,1;1,1)",
                                                                     "text: 'note'"]},
                       {"located": ["box", "edge-pair"], "description": "note"}),
             unit_step("DOCTYPE", {"prolog": "<!DOCTYPE x [<!ENTITY a \"aaaa\">]>"},
                       {"violations": [], "diagnostics": [diag("DIGITAL-RESULT-001")]})]
    facts = {"adapter": "Q-DIGITAL-30 adapter; tapeout read_lyrdb is still a stub, the adapter carries a minimal "
                        "reader that refuses a DOCTYPE (Q-DIGITAL-82)",
             "unit_test": "reports_test.cpp 'Polygon item', 'KLayout database: box, edge-pair, text and nested "
                          "categories (DF-RES-08)', 'KLayout database with a DOCTYPE is refused, not expanded'"}
    return _report_case("DF-RES-08", "hand-made .lyrdb and the captured drc.magic.lyrdb", steps, facts)


def df_res_09() -> DigitalCase:
    steps = [unit_step("two violations sorted", {"violations": [{"net": "n1", "partial": 300, "required": 100},
                                                                {"net": "n2", "partial": 500, "required": 400}]},
                       {"order": ["n1", "n2"], "ratios": ["3.00", "1.25"]}),
             unit_step("captured clean report", {"report": "40-openroad-checkantennas/reports/antenna.rpt"},
                       {"violations": []})]
    facts = {"order": "decreasing partial / required: 300/100 = 3.00 before 500/400 = 1.25",
             "unit_test": "reports_test.cpp 'Antenna violations sorted', 'antenna.rpt with three violations, and the "
                          "captured clean report (DF-RES-09)'"}
    return _report_case("DF-RES-09", "hand-made antenna.rpt and the captured clean report", steps, facts)


def df_res_10() -> DigitalCase:
    steps = [unit_step("one unmatched net", {"badnets": ["_123_"]},
                       {"unmatched_nets": ["_123_"], "metric_shown": "design__lvs_error__count"}),
             unit_step("captured spm run", {"report": "70-netgen-lvs/reports/lvs.netgen.json"},
                       {"matched": True, "unmatched_nets": [], "metric": {"design__lvs_error__count": "0"}})]
    facts = {"reader": "the M9 lvs-reports module publishes no JSON reader yet; the results module reads the members "
                       "the browser lists, limits of Q-DIGITAL-78",
             "unit_test": "reports_test.cpp 'LVS mismatch in a run', 'lvs.netgen.json of the captured spm run matches "
                          "(DF-RES-10)'"}
    return _report_case("DF-RES-10", "the captured lvs.netgen.json and a hand-made mismatch", steps, facts,
                        gate="G1-LL")


def df_res_11() -> DigitalCase:
    steps = [unit_step("zoom to a DRC violation", {"scale_um": "0.005", "box_um": ["10.000", "20.000", "10.140",
                                                                                    "21.000"]},
                       {"area": [2000, 4000, 2028, 4200], "center": [2014, 4100]}),
             unit_step("antenna net without DEF", {"nets": ["n1", "n2"], "def": None},
                       {"located": [], "diagnostics": [diag("DIGITAL-RESULT-003", "final DEF is needed to locate nets")]}),
             unit_step("off-grid coordinate", {"scale_um": "0.005", "x_um": ["0.0125", "-0.0125", "0.0175"]},
                       {"internal": [3, -3, 4], "diagnostics": [diag("DIGITAL-RESULT-002")]})]
    facts = {"rounding": "0.0125 / 0.005 = 2.5 -> 3, -2.5 -> -3, 3.5 -> 4 (round half away from zero); one warning "
                         "per report",
             "unit_test": "mapping_test.cpp 'Zoom to a DRC violation', 'Antenna net without DEF', 'Off-grid coordinates "
                          "round half away from zero, warned once per report'"}
    return _report_case("DF-RES-11", "spec scenarios", steps, facts)


def df_res_12() -> DigitalCase:
    steps = [unit_step("metric change", {"baseline": {"design__instance__area": 1200},
                                         "other": {"design__instance__area": 1140}},
                       {"absolute": "-60", "relative": "-5.00 %", "verdict": "better"}),
             unit_step("configuration change", {"baseline": {"FP_CORE_UTIL": 45}, "other": {"FP_CORE_UTIL": 40}},
                       {"config": [{"key": "FP_CORE_UTIL", "kind": "changed", "from": "45", "to": "40"}]}),
             unit_step("three runs, other design, layout diff", {"designs": ["spm", "spm", "counter"], "baseline": 1},
                       {"diagnostics": [diag("DIGITAL-RESULT-004"), diag("DIGITAL-RESULT-029")],
                        "layout_diff_available": False})]
    facts = {"relative": "(1140 - 1200) / |1200| = -5.00 %; area: lower is better",
             "layout": "the layout diff waits for hefesto-collaboration-and-diff (Q-DIGITAL-29)",
             "unit_test": "log_compare_test.cpp 'Metric change', 'Configuration change', 'Comparing more than two runs, "
                          "a baseline choice, other designs and the disabled layout diff (DF-RES-12)'"}
    return _report_case("DF-RES-12", "spec scenarios on copies of the spm run", steps, facts, gate="G1-LL")


def df_res_13() -> DigitalCase:
    steps = [unit_step("malformed files", {"resolved.json": "{ not json", "final/metrics.json": '{"a__b": 1, "c__d": tru'},
                       {"design": "unknown", "metrics_read": 1,
                        "diagnostics": [diag("DIGITAL-RESULT-001"), diag("DIGITAL-RESULT-001")]}),
             unit_step("iPadOS", {"platform": "ipados"},
                       {"browse": True, "map_to_layout": True, "rerun": False, "remove": False})]
    facts = {"isolation": "each malformed file gives one diagnostic; the rest of the run is shown",
             "unit_test": "summary_test.cpp 'Malformed run files are isolated (DF-RES-13)', 'Results on iPad'"}
    return _report_case("DF-RES-13", "a copy of the spm run with broken files", steps, facts)


def df_res_14() -> DigitalCase:
    out = ["design: spm", "librelane: 3.0.17", "pdk: sky130A / sky130_fd_sc_hd", "warnings: 32", "errors: 0",
           "duration: 0:00:00.000"] + [f"signoff {m} pass ({v})" for m, v in SPM_SIGNOFF]
    steps = [cli_step("sign-off table", ["--flow-results", SPM_RUN], {"exit": 0, "output": out})]
    facts = {"values": "final/metrics.json: the 13 counts are 0, timing__setup__ws 3.590931209580248 (< 0 fails), "
                       "timing__hold__ws 0.2531265546592231; all 15 default gates pass",
             "duration": "no start and end time: the sum of the step runtime.txt files (normalized to 0:00:00.000 by "
                         "the fixture job; Q-DIGITAL-81)",
             "unit_test": "summary_test.cpp 'Sign-off table of the captured spm run (DF-RES-14)'"}
    return r3_case("DF-RES-14", "the captured spm run's final/metrics.json", ["stdout text"], "cli", steps, facts,
                   gate="G1-LL")


# A one-metal technology with a GDS output style and a LEF routing name, found in the working directory.
MEXTEST_TECH = text("tech\n format 35\n mextest\nend\nplanes\n metal1,m1\nend\ntypes\n metal1 metal1,m1\nend\n"
                    "contact\nend\nstyles\n styletype mos\nend\ncompose\nend\nconnect\nend\n"
                    "cifoutput\nstyle gds\n scalefactor 5 nanometers\n gridlimit 5\n layer M1 metal1\n  calma 68 20\n"
                    "end\ncifinput\nend\ndrc\nend\nlef\n routing metal1 met1\nend\nextract\nend\n")
LDO_MAG = text("magic\ntech mextest\ntimestamp 0\n<< metal1 >>\nrect 0 0 400 200\n<< labels >>\n"
               "rlabel metal1 s 0 160 40 200 0 vdd\nport 1 nsew power bidirectional\n"
               "rlabel metal1 s 0 0 40 40 0 vss\nport 2 nsew ground bidirectional\n"
               "rlabel metal1 s 0 80 40 120 0 en\nport 3 nsew signal input\n"
               "rlabel metal1 s 360 80 400 120 0 vout\nport 4 nsew signal output\n<< end >>\n")
VH_TEMPLATE = ("// Black-box module generated by Hefesto {version} from cell ldo\n(* blackbox *)\nmodule ldo (\n"
               "`ifdef USE_POWER_PINS\n    inout vdd,\n    inout vss,\n`endif\n    input en,\n    output vout\n);\n"
               "endmodule\n")


def macro_json_text(cell: str, with_spice: bool) -> bytes:
    entry = {"gds": [f"dir::gds/{cell}.gds"], "lef": [f"dir::lef/{cell}.lef"], "vh": [f"dir::vh/{cell}.vh"]}
    if with_spice:
        entry["spice"] = [f"dir::spice/{cell}.spice"]
    return jdump({cell: entry}, indent=4)


def df_ms_05() -> DigitalCase:
    steps = [unit_step("pin swap at a block", {"layout": "DF-MS-13 input/layout.spice with u_spm/a on out1 and "
                                                         "u_spm/y on in1", "schematic": "top + LEF-pin stub of spm",
                                               "command": "lvs layout.spice schematic.spice setup.tcl comp.out -blackbox"},
                       {"comp.out": ["Circuit 1 cell spm and Circuit 2 cell spm are black boxes.",
                                     "Final result: Top level cell failed pin matching."]}),
             unit_step("no sign-off evidence", {"block": "spm without a metrics attachment"},
                       {"line": "spm: no sign-off evidence"})]
    facts = {"stub": ".subckt spm VPWR VGND a b y / .ends from the LEF pins in index order",
             "netgen": "the texts are netgen's (DF-MS-13 capture)",
             "unit_test": "blackbox_lvs_test.cpp 'Pin swap at a block', 'No sign-off evidence'"}
    return r3_case("DF-MS-05", "DF-MS-13 (netgen lvs -blackbox capture)", ["lvs_canonical"], "unit", steps, facts,
                   gate="G1-MAGIC")


def df_ms_06() -> DigitalCase:
    ports = [{"name": f"data[{i}]", "index": i + 1, "direction": "input"} for i in range(8)]
    ports.append({"name": "y", "index": 9, "direction": "output"})
    steps = [unit_step("bus pin on a symbol", {"block": "blk", "ports": ports},
                       {"pins": [{"name": "data[7:0]", "side": "left", "bus": True},
                                 {"name": "y", "side": "right", "bus": False}],
                        "template": "X@name @data[0] @data[1] @data[2] @data[3] @data[4] @data[5] @data[6] @data[7] "
                                    "@y blk"})]
    facts = {"sides": "inputs left; outputs right, then inouts and analog; power top; ground bottom; each group in "
                      "port index order",
             "bus": "data[0..7] contiguous, one direction: one bus pin data[7:0] at the place of index 1",
             "template": "the call in black-box port order (port index order when no view gives one)",
             "unit_test": "symbol_test.cpp 'Bus pin on a symbol', 'Symbol pin sides, group order, split buses and the "
                          "black-box call order (DF-MS-06)'"}
    return r3_case("DF-MS-06", "hand oracle (pin sides and order)", ["digital-json"], "unit", steps, facts)


def df_ms_07() -> DigitalCase:
    json_ = macro_json_text("ldo", False)
    steps = [cli_step("export ldo without SPICE", ["-T", "mextest", "--macro-export", "ldo", "out"],
                      {"exit": 0, "files": {"out/ldo/macro.json": {"sha256": sha256(json_), "bytes": len(json_)}},
                       "absent": ["out/ldo/spice", "out/.ldo.export-tmp"]}),
             unit_step("package tree and .vh text", {"cell": "ldo", "hefesto_version": "1.0.0"},
                       {"paths": ["gds/ldo.gds", "lef/ldo.lef", "vh/ldo.vh", "macro.json"],
                        "vh": VH_TEMPLATE.format(version="1.0.0")})]
    facts = {"macro.json": json_.decode(), "vh": "the spec's 'Module text' scenario; the version is masked",
             "unit_test": "macro_export_test.cpp 'Module text', 'Export an analog block'; cli_test.cpp 'hefesto-cli "
                          "--macro-export writes the macro package'"}
    return r3_case("DF-MS-07", "hand oracle (.vh text of the spec, package tree, macro.json)",
                   ["package_tree", "text equality (version masked)"], "cli", steps, facts,
                   files={"input/ldo.mag": LDO_MAG, "input/mextest.tech": MEXTEST_TECH})


def df_ms_08() -> DigitalCase:
    steps = [unit_step("port off the manufacturing grid", {"grid_um": "0.010", "port": "en", "x0_um": "0.005"},
                       {"diagnostics": [diag("DIGITAL-EXPORT-002", "Port en has the coordinate 0.005 um")],
                        "absent": ["ldo", ".ldo.export-tmp"]}),
             unit_step("zero-area port and duplicates", {"en": "zero width", "vin": "two indices"},
                       {"diagnostics": [diag("DIGITAL-EXPORT-002", "Port en has a zero-area label"),
                                        diag("DIGITAL-EXPORT-002", "both named vin"),
                                        diag("DIGITAL-EXPORT-004", "Port en does not touch the cell bounding box")]})]
    facts = {"grid": "1.0025 um at 0.005 um is 200.5 grid steps; the unit test raises the grid to 10 nm so the "
                     "same arithmetic is representable",
             "unit_test": "macro_export_test.cpp 'Port off the manufacturing grid', 'Zero-area port, duplicate names, "
                          "unselected supply and boundary warnings (DF-MS-08)'"}
    return r3_case("DF-MS-08", "hand oracle (pre-export errors, nothing written)", ["package_tree", "diagnostics"],
                   "unit", steps, facts)


def df_ms_10() -> DigitalCase:
    steps = [unit_step("LVS with a block on iPad", {"platform": "ipados flag", "block": "spm (LEF view only)"},
                       {"blackboxes": ".subckt spm VPWR VGND a b y\n.ends\n", "same_as_desktop": True})]
    facts = {"platform": "the black boxes come from stored views only (Q-DIGITAL-1)",
             "unit_test": "blackbox_lvs_test.cpp 'LVS with a block on iPad (DF-MS-10)'"}
    return r3_case("DF-MS-10", "DF-MS-13", ["lvs_canonical"], "unit", steps, facts, gate="G1-MAGIC")


def df_ms_04() -> DigitalCase:
    """A stored abstract spm placed with `block place` and extracted: the netlist DF-MS-12 captured from Magic."""
    spice = (CASES_DIR / "DF-MS-12" / "expected" / "top.spice").read_bytes()
    script = "; ".join(["drc off", "load top", "block place spm 0 0 -name u_spm",
                        *_wire("-10", "76", "1", "78", "vccd1"), *_wire("-10", "2", "1", "4", "vssd1"),
                        *_wire("-10", "30", "0.5", "31", "in1"), *_wire("-10", "40", "0.5", "41", "in2"),
                        *_wire("99.5", "40", "110", "41", "out1"), "extract all", "ext2spice hierarchy on",
                        "ext2spice blackbox on", "ext2spice format ngspice", "ext2spice top"])
    steps = [cli_step("import spm without a GDS view", ["--project=project", "-c", "block import src/final -name spm"],
                      {"exit": 0, "diagnostics": [diag("DIGITAL-BLOCK-004", "no GDS view")]}),
             cli_step("extract top with an instance of the block", ["--project=project", "-c", script],
                      {"exit": 0, "files": {"top.spice": {"sha256": sha256(spice), "bytes": len(spice)}}})]
    facts = {"block": "spm from a run's final/ with only its LEF view: abstract, LEFview TRUE (an abstract black box)",
             "netlist": "an empty subcircuit spm with its ports in port index order (VPWR VGND a b y) and one call "
                        "Xu_spm vccd1 vssd1 in1 in2 out1 spm: byte-identical to DF-MS-12's Magic capture",
             "transistor": "block extraction spm transistor is refused without a GDS view (DIGITAL-BLOCK-004)",
             "unit_test": "rep_test.cpp 'Transistor-level extraction uses the full representation', 'Transistor-level "
                          "extraction is refused without a GDS view'"}
    files = {"input/project/hefesto.project": project_file(), "input/src/final/lef/spm.lef": text(lef_text("spm"))}
    return r3_case("DF-MS-04", "hand oracle, and DF-MS-12", ["spice_canonical"], "cli", steps, facts, files=files,
                   note="Round 3: the DF-MS-12 layout built with a stored block; the expected netlist is DF-MS-12's "
                        "Magic capture.")


RES_MS_CASES = {"DF-RES-01": df_res_01, "DF-RES-02": df_res_02, "DF-RES-03": df_res_03, "DF-RES-04": df_res_04,
                "DF-RES-05": df_res_05, "DF-RES-06": df_res_06, "DF-RES-07": df_res_07, "DF-RES-08": df_res_08,
                "DF-RES-09": df_res_09, "DF-RES-10": df_res_10, "DF-RES-11": df_res_11, "DF-RES-12": df_res_12,
                "DF-RES-13": df_res_13, "DF-RES-14": df_res_14, "DF-MS-04": df_ms_04, "DF-MS-05": df_ms_05, "DF-MS-06": df_ms_06, "DF-MS-07": df_ms_07,
                "DF-MS-08": df_ms_08, "DF-MS-10": df_ms_10}


# --- the other cases: manifests only -----------------------------------------------------------------------------

def planned(case_id: str, status: str, round_: str, reference: str, comparators: list[str], gate: str = "",
            note: str = "") -> DigitalCase:
    return DigitalCase(case_id, status, round_, reference, comparators, "none", gate=gate, note=note)


PLANNED = {
    **{f"DF-RES-{n:02d}": ("pending-r3", "R3", "the captured LibreLane spm runs (final/metrics.json, lvs.netgen.json)",
                           ["digital-json"], "G1-LL", "") for n in (1, 2, 3, 5, 10, 12, 14)},
    **{f"DF-RES-{n:02d}": ("pending-r3", "R3", "hand-made report files (spec grammars) plus the captured reports",
                           ["digital-json"], "", "") for n in (4, 6, 8, 9, 11, 13)},
    "DF-RES-07": ("pending-r3", "R3", "hand-made report files; the real OpenROAD .drc of the captured run",
                  ["digital-json"], "G1-LL", ""),
    "DF-MS-05": ("pending-r3", "R3", "DF-MS-13", ["lvs_canonical"], "G1-MAGIC", ""),
    "DF-MS-06": ("pending-r3", "R3", "hand oracle (pin sides and order)", ["digital-json"], "", ""),
    "DF-MS-07": ("pending-r3", "R3", "hand oracle (.vh text of the spec, package tree, macro.json)",
                 ["package_tree", "text equality (version masked)"], "", ""),
    "DF-MS-08": ("pending-r3", "R3", "hand oracle (pre-export errors, nothing written)",
                 ["package_tree", "text equality (version masked)"], "", ""),
    "DF-MS-10": ("pending-r3", "R3", "DF-MS-13", ["lvs_canonical"], "G1-MAGIC", ""),
}

# --- live cases (task 6.5; the librelane-fixtures job) ------------------------------------------------------------

LIVE_JOB = "golden-capture.yml librelane-fixtures (tools/golden/librelane_fixtures/live.py)"
LIVE_FLOW_RUN = ["hefesto-cli", "--no-log", "--pdk-root=<.librelane/pdk>", "--flow-run", "<design>",
                 "--allow-external-flow", "-tag", "live", "-pdk", "sky130A", "-scl", "sky130_fd_sc_hd"]
LIVE_INSTALL = ("flow install add live native tools/golden/librelane_fixtures/librelane_in_image.sh "
                "-env LIBRELANE_IMAGE=<[tools.librelane] image@image_digest>")
# The green librelane-fixtures runs of each live case (golden-capture.yml dispatches; task 6.5).
LIVE_RUNS: dict[str, list[str]] = {"DF-RUN-15": ["49732149068", "49739616496"], "DF-MS-09": ["49739616496"]}


def live_case(case_id: str, reference: str, comparators: list[str], steps: list[dict], facts: dict) -> DigitalCase:
    value = {"schema": 1, "id": case_id, "pdk": {"name": "sky130A", "version": "8afc8346a57fe1ab7934ba5a6056ea8b43078e71",
                                                 "scl": "sky130_fd_sc_hd"},
             "steps": steps, "facts": {"job": LIVE_JOB, "runs": LIVE_RUNS[case_id], **facts}}
    return DigitalCase(case_id, "live", "R4", reference, comparators, "none",
                       note="Live case (task 6.5): CI only, in the librelane-fixtures job.",
                       files={"expected/live/oracle.json": jdump(value)},
                       outputs=[("expected/live/oracle.json", "digital-json", [])])


def df_run_15() -> DigitalCase:
    steps = [{"name": "register the image as a native installation", "mode": "live", "command": LIVE_INSTALL,
              "expect": {"exit": 0, "output": ["version 3.0.17 tested 1"]}},
             {"name": "Classic flow on spm through hefesto-cli", "mode": "live",
              "args": [a.replace("<design>", "<the image's spm example>") for a in LIVE_FLOW_RUN],
              "expect": {"exit": 0, "json_subset": {"runs/live/hefesto-run.json": {"status": "succeeded"}},
                         "compare": {"runs/live/final/metrics.json": {
                             "with": f"{FIXTURE_RUNS}/spm/runs/fixture/final/metrics.json",
                             "comparator": "digital-json:tol=1e-6/1e-9"}}}}]
    facts = {"check": "live.py check-run15",
             "tolerance": "digital-json:tol=1e-6/1e-9 (Q-DIGITAL-113): the fixture comes from the same image and PDK"}
    return live_case("DF-RUN-15", "LibreLane Classic flow on spm in the capture image (librelane-fixtures job)",
                     ["status succeeded", "digital-json:tol=1e-6/1e-9 (hefesto-output-determinism)"], steps, facts)


def df_ms_09() -> DigitalCase:
    steps = [{"name": "export the ldo package", "mode": "live",
              "args": ["hefesto-cli", "--no-log", "-T", "sky130A", "--macro-export", "ldo", "pkg"],
              "expect": {"exit": 0, "paths": ["pkg/ldo/gds/ldo.gds", "pkg/ldo/lef/ldo.lef", "pkg/ldo/vh/ldo.vh",
                                              "pkg/ldo/macro.json"]}},
             {"name": "SPM_example of spm-user_project_wrapper with the package", "mode": "live",
              "operation": {"macros": {"ldo": {"from": "pkg/ldo/macro.json", "below": "ldo/",
                                               "instances": {"u_ldo": {"location": [400, 400], "orientation": "N"}}}},
                            "IGNORE_DISCONNECTED_MODULES": ["ldo"],
                            "verilog": "SPM_example gets output ldo_vout and ldo u_ldo (.en(wb_rst_i), .vout(ldo_vout))"}},
             {"name": "Classic flow through hefesto-cli", "mode": "live",
              "args": [a.replace("<design>", "<the SPM_example variant>") for a in LIVE_FLOW_RUN],
              "expect": {"exit": 0, "json_subset": {
                  "runs/live/hefesto-run.json": {"status": "succeeded"},
                  "runs/live/final/metrics.json": {"magic__drc_error__count": 0, "design__lvs_error__count": 0}},
                  "def_contains": "u_ldo ldo"}}]
    facts = {"check": "live.py check-ms09",
             "ldo": "a 40 x 40 um sky130A cell with en (input) and vout (output) on met2 (live.py LDO_MAG)"}
    return live_case("DF-MS-09", "ldo package in a spm-user_project_wrapper variant (librelane-fixtures job)",
                     ["LibreLane status", "Magic DRC and Netgen LVS metrics 0"], steps, facts)


LIVE = {"DF-RUN-15": df_run_15, "DF-MS-09": df_ms_09}

HAND = {"DF-IMP-01": df_imp_01, "DF-IMP-02": df_imp_02, "DF-IMP-03": df_imp_03, "DF-IMP-04": df_imp_04, "DF-IMP-05": df_imp_05,
        "DF-IMP-06": df_imp_06, "DF-IMP-07": df_imp_07, "DF-IMP-08": df_imp_08, "DF-IMP-09": df_imp_09,
        "DF-IMP-10": df_imp_10, "DF-IMP-11": df_imp_11, "DF-IMP-12": df_imp_12, "DF-IMP-13": df_imp_13,
        "DF-IMP-14": df_imp_14, "DF-IMP-15": df_imp_15, "DF-IMP-18": df_imp_18, "DF-IMP-19": df_imp_19,
        "DF-MS-01": df_ms_01, "DF-MS-02": df_ms_02, "DF-MS-03": df_ms_03, "DF-MS-11": df_ms_11}
HAND.update(RUN_CASES)  # round 2: the fake-librelane cases (status fake-r2)
MAGIC = {"DF-IMP-16": df_imp_16, "DF-IMP-17": df_imp_17, "DF-MS-12": df_ms_12, "DF-MS-13": df_ms_13,
         "DF-MS-14": df_ms_14}

HAND.update(RES_MS_CASES)  # R3 in R2: the DF-RES and DF-MS hand oracles (status hand-r3)


def all_cases(rows: dict[str, Row] | None = None) -> list[tuple[Row, DigitalCase]]:
    rows = rows or read_rows()
    cases = []
    for case_id, row in rows.items():
        if case_id in HAND:
            case = HAND[case_id]()
        elif case_id in MAGIC:
            case = MAGIC[case_id](row)
        elif case_id in LIVE:
            case = LIVE[case_id]()
        elif case_id in PLANNED:
            case = planned(case_id, *PLANNED[case_id])
        else:
            raise SystemExit(f"{case_id}: no plan in {DRIVER}")
        cases.append((row, case))
    return sorted(cases, key=lambda rc: _order(rc[1].id))


def _order(case_id: str) -> tuple[int, int]:
    prefix, number = case_id.rsplit("-", 1)
    return (["DF-IMP", "DF-RUN", "DF-RES", "DF-MS"].index(prefix), int(number))


# --- writing -----------------------------------------------------------------------------------------------------

def toml_str(value: str) -> str:
    return json.dumps(value, ensure_ascii=False)


def toml_list(values) -> str:
    return "[" + ", ".join(toml_str(v) for v in values) + "]"


def digital_toml(row: Row, case: DigitalCase) -> str:
    lines = [HEADER.rstrip("\n"), f"# Written by tools/golden/authoring/{DRIVER}; do not edit.", "schema = 1",
             f"id = {toml_str(case.id)}", f"area = {toml_str(AREA)}", f"capability = {toml_str(row.capability)}",
             f"requirements = {toml_list(row.requirements)}", f"status = {toml_str(case.status)}",
             f"round = {toml_str(case.round)}", f"gate = {toml_str(case.gate)}",
             f"reference = {toml_str(case.reference)}", f"comparators = {toml_list(case.comparators)}",
             f"replay = {toml_str(case.replay)}", f"requires_commands = {toml_list(case.requires_commands)}"]
    if case.note:
        lines.append(f"note = {toml_str(case.note)}")
    for path, comparator, masks in case.outputs:
        lines += ["", "[[outputs]]", f"path = {toml_str(path)}", f"comparator = {toml_str(comparator)}",
                  f"masks = {toml_list(masks)}"]
    return "\n".join(lines) + "\n"


def case_files(row: Row, case: DigitalCase) -> dict[Path, bytes]:
    root = CASES_DIR / case.id
    out = {root / "digital.toml": text(digital_toml(row, case))}
    out.update({root / rel: data for rel, data in case.files.items()})
    if case.tcl is not None:
        out[root / "case.toml"] = text(tclcase.case_toml(case.tcl))
        out[root / "input" / "commands.tcl"] = text(tclcase.script(case.tcl))
        for name, content in case.tcl.files.items():
            out[root / "input" / name] = content if isinstance(content, bytes) else text(content)
    if case.netgen is not None:
        out[root / "case.toml"] = text(case.netgen)
    return out


def check_rows(rows: dict[str, Row]) -> None:
    for row in rows.values():
        unknown = [r for r in row.requirements if r not in spec_headings(row.capability)]
        if unknown:
            raise SystemExit(f"{row.id}: not a requirement of {row.capability}: {unknown}")


def planned_writes(cases: list[tuple[Row, DigitalCase]]) -> dict[Path, bytes]:
    writes: dict[Path, bytes] = {}
    for row, case in cases:
        writes.update(case_files(row, case))
    return writes


def stale_files(cases: list[tuple[Row, DigitalCase]], writes: dict[Path, bytes]) -> list[Path]:
    """Authored files no case writes any more (everything under a case directory except expected/ from capture)."""
    stale = []
    for _row, case in cases:
        root = CASES_DIR / case.id
        for path in sorted(root.rglob("*")) if root.is_dir() else []:
            rel = path.relative_to(root)
            captured = rel.parts[0] == "expected" and (len(rel.parts) < 2 or rel.parts[1] != "hand")
            if path.is_file() and path not in writes and not captured:
                stale.append(path)
    known = {case.id for _row, case in cases}
    stale += sorted(p for p in CASES_DIR.glob("*/digital.toml") if p.parent.name not in known)
    return stale


def dispatch_command(cases: list[tuple[Row, DigitalCase]]) -> str:
    dirs = [f"tests/golden/DIGITAL/cases/{c.id}" for _r, c in cases if c.status == "magic-g1"]
    return f"gh workflow run golden-capture.yml --ref <branch> -f mode=capture -f cases=\"{' '.join(dirs)}\""


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--check", action="store_true", help="exit 1 if a write would change a file")
    parser.add_argument("--dispatch", action="store_true", help="print the golden-capture.yml dispatch command")
    args = parser.parse_args(argv)
    rows = read_rows()
    check_rows(rows)
    cases = all_cases(rows)
    if args.dispatch:
        print(dispatch_command(cases))
        return 0
    writes = planned_writes(cases)
    changed = [path for path, data in writes.items() if not path.is_file() or path.read_bytes() != data]
    stale = stale_files(cases, writes)
    if args.check:
        for path in changed + stale:
            print(f"out of date: {path.relative_to(REPO)}")
        return 1 if changed or stale else 0
    for path in changed:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(writes[path])
    for path in stale:
        path.unlink()
    print(f"{len(cases)} cases; {len(changed)} file(s) written, {len(stale)} stale file(s) removed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The TAPEOUT-SHUTTLE golden cases (openspec/changes/m13-tapeout-shuttle design D13, task 5.2).

Writes ``tests/golden/TAPEOUT/cases/TAPEOUT-SHUTTLE-NN/`` for NN = 01..16 and the TAPEOUT-SHUTTLE rows of
``tests/golden/TAPEOUT/CASES.md`` (they replace the PKG-01..08 rows; every other row is left as it is).

The reference of these cases is each program's own tool, not Magic, so a case has no ``case.toml`` (that
manifest names a reference tool of ``goldenlib/case.py``). It has a ``shuttle.toml`` instead:

    schema = 1
    id = "TAPEOUT-SHUTTLE-02"
    area = "TAPEOUT"
    capability = "tapeout-shuttle-packages"
    requirements = ["Built-in program profiles"]
    oracle = "..."              # the reference (program tool at its pin, Magic, coreutils, hand-derived)
    status = "capture-r1"       # capture-r1: captured by tools/golden/shuttle_validate.py in CI, round 1
                                # hand: the expected files are hand-derived and written here
                                # pending-r2: the expected files need a package Hefesto writes (task 8.6)
    note = "..."
    [[outputs]]                 # each compared output under expected/
    path = "expected/program/selection.json"
    comparator = "bytes"        # a comparator of tools/golden/compare
    masks = []

``input/`` holds the inputs, ``expected/hand/`` the hand-derived oracles (written by this script),
``expected/magic/`` and ``expected/program/`` the captured outputs with ``expected/shuttle-provenance.json``
(written only by ``shuttle_validate.py capture`` in the CI capture image, never here). Program files are
never copied into a case: the capture reads them from the image (``/opt/programs``), except the
ttsky-verilog-template ``info.yaml`` (Apache-2.0), committed verbatim as the input of TAPEOUT-SHUTTLE-04
and checked against its SHA-256 at a42e6662.

Usage (from the repository root; ``-I``: no implicit path entries):

    python3 -I tools/golden/authoring/shuttle_cases.py             # write the cases and the CASES.md rows
    python3 -I tools/golden/authoring/shuttle_cases.py --check     # exit 1 if a write would change a file
    python3 -I tools/golden/authoring/shuttle_cases.py --dispatch  # the golden-capture.yml dispatch command
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import shuttle_layouts as lay  # noqa: E402

REPO = HERE.parents[2]
AREA_DIR = REPO / "tests" / "golden" / "TAPEOUT"
CASES_DIR = AREA_DIR / "cases"
CASES_MD = AREA_DIR / "CASES.md"
SPEC = REPO / "openspec" / "specs" / "tapeout-shuttle-packages" / "spec.md"
CAPABILITY = "tapeout-shuttle-packages"
PREFIX = "TAPEOUT-SHUTTLE-"

# ttsky-verilog-template @ a42e6662 info.yaml (Apache-2.0), the template TAPEOUT-SHUTTLE-04 edits.
TEMPLATE_INFO = CASES_DIR / f"{PREFIX}04" / "input" / "template-info.yaml"
TEMPLATE_INFO_SHA256 = "3b149957d61b8516f55e0d613919691eb04c1728daa762e17343b919f13b78f2"
TEMPLATE_INFO_URL = ("https://raw.githubusercontent.com/TinyTapeout/ttsky-verilog-template/"
                     "a42e6662fab316e93b4e26399e21d41664a460b7/info.yaml")
PENDING_R2 = "pending R2 (task 8.6): the expected files need a package Hefesto writes (PACKAGE, CMD)"


@dataclass
class ShuttleCase:
    """One row of CASES.md and its case directory."""
    number: int
    requirements: tuple[str, ...]
    inputs_md: str
    captures_md: str
    oracle: str
    status: str
    note: str = ""
    files: dict[str, bytes] = field(default_factory=dict)  # case-relative path -> bytes
    outputs: tuple[tuple[str, str, tuple[str, ...]], ...] = ()  # (path, comparator, masks)
    decisions: str = ""  # appended to the CASES.md requirement cell, e.g. "(Q-TAPEOUT-24)"

    @property
    def id(self) -> str:
        return f"{PREFIX}{self.number:02d}"


def text(value: str) -> bytes:
    return value.encode("utf-8")


def jtext(value) -> bytes:
    return text(json.dumps(value, indent=2, ensure_ascii=False) + "\n")


# --- profiles (TAPEOUT-SHUTTLE-01) --------------------------------------------------------------------

def base_profile() -> dict:
    """A minimal profile with every field of "Program profile format"."""
    return {
        "id": "test-minimal", "version": 1, "title": "Minimal test profile", "url": "https://example.invalid/",
        "pdk": {"family": "sky130", "variants": ["sky130A"]},
        "slots": [{"name": "die", "width_um": 100.0, "height_um": 100.0}],
        "top": {"literal": "top"},
        "layers": {"valid": [], "forbidden": ["met5.drawing"], "boundary": "prBoundary.boundary", "pin_layers": []},
        "requires": {"seal_ring": False, "fill": False, "lvs": False, "origin_zero": True, "dbu_0_001": True},
        "checks": [],
        "package": [{"path": "gds/{top}.gds", "generator": "gds", "required": True}],
        "notes": "",
        "verification": {"sources": [{"url": "https://example.invalid/", "read": "2026-12-02"}], "unverified": []},
    }


def deep(depth: int):
    value: list | int = 0
    for _ in range(depth):
        value = [value]
    return value


def profile_inputs() -> tuple[dict[str, bytes], list[dict]]:
    """The five profiles of row 01 and their hand-derived verdicts."""
    unknown = base_profile() | {"x_vendor_note": "kept and ignored"}
    schema = base_profile() | {"version": "seven"}
    pdk = base_profile() | {"pdk": {"family": "freepdk45", "variants": ["freepdk45"]}}
    traversal = base_profile() | {"package": [{"path": "../../.ssh/config", "generator": "copy", "required": True}]}
    # A 33-deep array under an unknown key: depth 33 counted from the top-level object (depth 1).
    too_deep = base_profile() | {"x_deep": deep(32)}
    files = {"unknown-key.json": unknown, "schema-error.json": schema, "pdk-not-manufacturable.json": pdk,
             "path-traversal.json": traversal, "too-deep.json": too_deep}
    verdicts = [
        {"input": "unknown-key.json", "verdict": "accept", "rule": "unknown keys are kept and ignored"},
        {"input": "schema-error.json", "verdict": "reject", "rule": "schema: version is an integer"},
        {"input": "pdk-not-manufacturable.json", "verdict": "reject",
         "rule": "pdk family freepdk45 is not manufacturable (hefesto-pdk-manager)"},
        {"input": "path-traversal.json", "verdict": "reject", "rule": "package path ../../.ssh/config has a '..' segment",
         "names": "../../.ssh/config", "listed_by_shuttle_profiles": False},
        {"input": "too-deep.json", "verdict": "reject", "rule": "nesting depth 33 exceeds the limit of 32"},
    ]
    encoded = {f"input/profiles/{name}": text(json.dumps(value, indent=1) + "\n") for name, value in files.items()}
    return encoded, verdicts


def case_01() -> ShuttleCase:
    files, verdicts = profile_inputs()
    files["expected/hand/verdicts.json"] = jtext(verdicts)
    return ShuttleCase(
        1, ("Program profile format", "Package input limits"),
        "profiles: unknown key, schema error, non-manufacturable PDK, `../` path, over-deep JSON",
        "accept/reject, codes", "hand-derived", "hand",
        note="Codes are those PROFILE assigns (task 3.1/3.2); the hand oracle fixes the verdict and the rule.",
        files=files, outputs=(("expected/hand/verdicts.json", "bytes", ()),), decisions="(Q-TAPEOUT-24)")


# --- Tiny Tapeout data (02-05) ------------------------------------------------------------------------

DIE_AREA_TCL = """\
# TAPEOUT-SHUTTLE-02: the die area Magic reads from a Tiny Tapeout template DEF (DIEAREA -> FIXED_BBOX).
# Every step is caught, so the script always reaches quit; a failed step is recorded as "error <step> <message>".
set out [open die_area_{tiles}.txt w]
proc step {{name script}} {{
    global out
    puts stderr "step $name"
    if {{[catch {{uplevel #0 $script}} result]}} {{
        puts $out "error $name $result"
        return ""
    }}
    return $result
}}
step tech {{tech load shuttle130.tech -noprompt}}
puts $out "tech [step name {{tech name}}]"
step def {{def read {stem}}}
step load {{load tt_um_template}}
puts $out "def {stem}.def"
puts $out "fixed_bbox [step property {{property FIXED_BBOX}}]"
puts $out "cif_scale_output [step scale {{cif scale output}}]"
close $out
quit -noprompt
"""


def case_02() -> ShuttleCase:
    files = {"input/shuttle130.tech": text(lay.TECH)}
    for tiles in ("1x1", "2x2"):
        files[f"input/die_area_{tiles}.tcl"] = text(DIE_AREA_TCL.format(stem=f"tt_block_{tiles}_pg", tiles=tiles))
    files["input/program.json"] = jtext({"tech": "sky130A", "tiles": ["1x1", "2x2"],
                                         "defs": ["tech/sky130A/def/tt_block_1x1_pg.def",
                                                  "tech/sky130A/def/tt_block_2x2_pg.def"]})
    return ShuttleCase(
        2, ("Built-in program profiles",), "sky130A TT `tiles: 1x1`, `2x2`",
        "die area, forbidden layers",
        "tt-support-tools `tech_data.py`, `tile_sizes.yaml`; `tt_block_*_pg.def` DIEAREA read by Magic `def read`",
        "capture-r1", note="Magic reads the template's statements through DIEAREA (shuttle_validate.py def_head): "
        "its def read of the whole template does not return on the case technology.", files=files,
        outputs=(("expected/magic/die_area_1x1.txt", "bytes", ()), ("expected/magic/die_area_2x2.txt", "bytes", ()),
                 ("expected/program/tech_data.json", "bytes", ())))


INFO_BASE = {
    "project": {"title": "Hefesto shuttle test", "author": "Hefesto", "discord": "", "description": "Golden case",
                "language": "Verilog", "clock_hz": 0, "tiles": "1x1", "top_module": "tt_um_hefesto_inv",
                "source_files": ["project.v"]},
    "pinout": {f"{bus}[{i}]": "" for bus in ("ui", "uo", "uio") for i in range(8)},
    "yaml_version": 6,
}


def yaml_scalar(value) -> str:
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, int):
        return str(value)
    return json.dumps(value)


def yaml_text(data: dict) -> str:
    """A plain block-style YAML document of ``data`` (the subset of Q-TAPEOUT-23)."""
    lines = []
    for key, value in data.items():
        if not isinstance(value, dict):
            lines.append(f"{key}: {yaml_scalar(value)}")
            continue
        lines.append(f"{key}:")
        for sub, item in value.items():
            if isinstance(item, list):
                lines.append(f"  {sub}:")
                lines += [f"    - {yaml_scalar(entry)}" for entry in item]
            else:
                lines.append(f"  {sub}: {yaml_scalar(item)}")
    return "\n".join(lines) + "\n"


def info(project: dict | None = None, drop_pin: str | None = None) -> str:
    data = json.loads(json.dumps(INFO_BASE))
    data["project"].update(project or {})
    if drop_pin:
        del data["pinout"][drop_pin]
    return yaml_text(data)


SELECTION = (  # (name, tech, project fields), TAPEOUT-SHUTTLE-03
    ("sky130-analog-vapwr", "sky130A", {"tiles": "1x2", "analog_pins": 2, "uses_vapwr": True}),
    ("sky130-analog", "sky130A", {"tiles": "1x2", "analog_pins": 2}),
    ("ihp-digital", "ihp-sg13g2", {"tiles": "2x2"}),
    ("gf180-digital", "gf180mcuD", {"tiles": "2x2"}),
    ("gf180-analog-vapwr", "gf180mcuD", {"tiles": "2x2", "analog_pins": 1, "uses_vapwr": True}),
    ("sky130-digital", "sky130A", {"tiles": "1x1"}),
)


def case_03() -> ShuttleCase:
    files = {f"input/selection/{name}/info.yaml": text(info(fields)) for name, _, fields in SELECTION}
    files["input/selection.json"] = jtext([{"name": name, "tech": tech} for name, tech, _ in SELECTION])
    return ShuttleCase(
        3, ("Tiny Tapeout pin template selection",),
        "pin template selection: analog with and without VAPWR (sky130A, gf180mcuD), IHP digital, gf180 digital, "
        "sky130 digital", "DEF path",
        "tt-support-tools `precheck.py` selection (its own lines at the pin), run in CI on the same `info.yaml`",
        "capture-r1", files=files, outputs=(("expected/program/selection.json", "bytes", ()),))


def template_info() -> str:
    data = TEMPLATE_INFO.read_bytes()
    if hashlib.sha256(data).hexdigest() != TEMPLATE_INFO_SHA256:
        raise SystemExit(f"{TEMPLATE_INFO}: SHA-256 differs from ttsky-verilog-template @ a42e6662")
    return data.decode("utf-8")


def fill_template(template: str) -> str:
    """The template with the fields a user fills before export, and an unknown key in ``project``."""
    out = template.replace('  title:        ""      # Project title',
                           '  title:        "Hefesto counter"      # Project title')
    out = out.replace('  author:       ""      # Your name', '  author:       "Hefesto"      # Your name')
    out = out.replace('  description:  ""      # One line',
                      '  description:  "A counter"      # One line')
    out = out.replace('    - "project.v"\n', '    - "project.v"\n\n  # Kept by every editor (unknown key).\n'
                                              '  hefesto_unknown_key: "kept"\n')
    if out.count('"Hefesto') != 2 or "hefesto_unknown_key" not in out:
        raise SystemExit("template info.yaml: an expected line was not found")
    return out


EDITS = {"project.tiles": "2x2", "project.top_module": "tt_um_hefesto_counter"}


def edited(filled: str) -> str:
    """The hand-derived result of EDITS: only the two value tokens change, comments and spacing stay."""
    out = filled.replace('  tiles: "1x1"          #', '  tiles: "2x2"          #')
    out = out.replace('  top_module:  "tt_um_example"', '  top_module:  "tt_um_hefesto_counter"')
    changed = [i for i, (a, b) in enumerate(zip(filled.splitlines(), out.splitlines())) if a != b]
    if len(changed) != 2 or len(filled.splitlines()) != len(out.splitlines()):
        raise SystemExit(f"TAPEOUT-SHUTTLE-04: the edit must change exactly two lines, changed {changed}")
    return out


def case_04() -> ShuttleCase:
    template = template_info()
    filled = fill_template(template)
    files = {"input/template-info.yaml": text(template), "input/info.yaml": text(filled),
             "input/edit.json": jtext({"set": EDITS}),
             "expected/hand/info.yaml": text(edited(filled))}
    return ShuttleCase(
        4, ("Tiny Tapeout metadata",),
        "`info.yaml` edit: change `tiles` and `top_module` of the template file, keep comments and an unknown key",
        "file, loader verdict",
        "tt-support-tools project loader accepts it; PyYAML `safe_load` equals the expected mapping; text diff "
        "limited to the edited lines (hand)", "capture-r1",
        note="expected/hand/info.yaml is hand-derived from ttsky-verilog-template @ a42e6662 (input/template-info.yaml).",
        files=files, outputs=(("expected/hand/info.yaml", "bytes", ()),
                              ("expected/program/loader.json", "bytes", ()),
                              ("expected/program/safe_load.json", "bytes", ())))


METADATA_ERRORS = (  # TAPEOUT-SHUTTLE-05
    ("vapwr-no-analog", {"uses_vapwr": True, "analog_pins": 0}, None),
    ("missing-pinout-key", {}, "ui[3]"),
    ("top-module-prefix", {"top_module": "my_counter"}, None),
)


def case_05() -> ShuttleCase:
    files = {f"input/info/{name}.yaml": text(info(fields, drop)) for name, fields, drop in METADATA_ERRORS}
    return ShuttleCase(
        5, ("Tiny Tapeout metadata",),
        "`uses_vapwr: true`, `analog_pins: 0`; missing pinout key; `top_module` without `tt_um_`",
        "error texts", "tt-support-tools messages (`project_info.py` loader; `precheck.py` VAPWR check)",
        "capture-r1", files=files, outputs=(("expected/program/errors.json", "bytes", ()),))


# --- Package cases (06-16) ----------------------------------------------------------------------------

SKY_1X1 = (16100, 11152)       # 161.00 x 111.52 um in 10 nm units
SKY_ANALOG_1X2 = (14536, 22576)  # tt_analog_1x2_3v3.def DIEAREA


def digital_tile() -> dict[str, bytes]:
    pins = lay.tile_pins(14674, 276, SKY_1X1[1])
    power = lay.power_stripes(("VDPWR", "VGND"), SKY_1X1[1])
    return {"input/shuttle130.tech": text(lay.TECH), "input/inv.mag": text(lay.INV),
            "input/tt_um_hefesto_inv.mag": text(lay.tile_top(SKY_1X1, pins, power))}


WRITE_VIEWS_TCL = """\
# TAPEOUT-SHUTTLE-06: Magic's GDS and LEF of the assembled top (the package views Hefesto writes in R2).
tech load shuttle130.tech -noprompt
puts "tech [tech name]"
load tt_um_hefesto_inv
gds datestamp 0
gds write tt_um_hefesto_inv
lef write tt_um_hefesto_inv
# Informative probes for the capture log (logs/, not compared); they run after the writes.
foreach probe {{cif ostyle} {select top cell} {what -list} {cif write diag_probe} {save diag_probe}} {
    catch {uplevel #0 $probe} result
    puts stderr "probe {$probe}: $result"
}
quit -noprompt
"""


def case_06() -> ShuttleCase:
    files = digital_tile() | {
        "input/write_views.tcl": text(WRITE_VIEWS_TCL),
        "input/info.yaml": text(info({"title": "Inverter chain"})),
        "input/export.json": jtext({"profile": "tinytapeout-sky130A", "top": "tt_um_hefesto_inv",
                                    "target": "a clone of ttsky-verilog-template @ a42e6662 (/opt/programs)",
                                    "untouched": [".github/"]})}
    return ShuttleCase(
        6, ("Package layout templates", "Generated companion views", "Reproduced program prechecks"),
        "sky130A digital tile (inverter chain) exported into a ttsky-verilog-template clone",
        "file list, untouched `.github/`, precheck check names, order and verdicts, GDS (stream comparators), "
        "LEF (`lef-text`)",
        "tt-support-tools precheck on the package; Magic `gds write` and `lef write` of the same assembled top",
        "capture-r1",
        note="R1 captures Magic's GDS and LEF; the package file list and precheck verdicts are " + PENDING_R2,
        files=files, outputs=(("expected/magic/tt_um_hefesto_inv.gds", "stream-hierarchy", ("gds-mod-dates",)),
                              ("expected/magic/tt_um_hefesto_inv.lef", "lef-text", ())))


def case_07() -> ShuttleCase:
    pins = lay.tile_pins(13110, 276, SKY_ANALOG_1X2[1]) + lay.analog_pins(13617, 1932, 1)
    power = lay.power_stripes(("VDPWR", "VGND", "VAPWR"), SKY_ANALOG_1X2[1])
    ports = ["ui_in[7:0]", "uo_out[7:0]", "uio_in[7:0]", "uio_out[7:0]", "uio_oe[7:0]", "ua[0:0]", "ena", "clk",
             "rst_n", "VGND", "VDPWR", "VAPWR"]
    files = {"input/shuttle130.tech": text(lay.TECH), "input/inv.mag": text(lay.INV),
             "input/tt_um_hefesto_analog.mag": text(lay.tile_top(SKY_ANALOG_1X2, pins, power)),
             "input/info.yaml": text(info({"tiles": "1x2", "top_module": "tt_um_hefesto_analog", "analog_pins": 1,
                                           "uses_vapwr": True})),
             "expected/hand/ports.json": jtext({"module": "tt_um_hefesto_analog", "ports_in_order": ports,
                                                "rule": "Q-TAPEOUT-29 (a): template order, buses collapsed"})}
    return ShuttleCase(
        7, ("Generated companion views",), "sky130A analog tile with `ua[0]`, VAPWR", "`src/project.v`, verdicts",
        "hand-derived Verilog port list; tt-support-tools precheck (Analog pin check, Power pin check)",
        "pending-r2", note="The port order is hand-derived (expected/hand/ports.json); the Verilog text and the "
        "precheck verdicts are " + PENDING_R2, files=files, decisions="(Q-TAPEOUT-29)")


IHP_2X2 = (419520, 313740)  # nm, tt_block_2x2_pgvdd.def DIEAREA (ihp-sg13g2)


def ihp_tile_gds() -> bytes:
    """An ihp-sg13g2 2x2 digital tile: prBoundary (189/4), template pins on Metal4 (50/0, labels 50/25)."""
    elements = [lay.gds_rect(189, 4, (0, 0, *IHP_2X2))]
    for k, name in enumerate(lay.DIGITAL_PINS):
        x = 191040 - 3840 * k
        elements += [lay.gds_rect(50, 0, (x - 150, IHP_2X2[1] - 1000, x + 150, IHP_2X2[1])),
                     lay.gds_label(50, 25, (x, IHP_2X2[1] - 500), name)]
    for i, name in enumerate(("VDPWR", "VGND")):
        box = (2000 + 6000 * i, 5000, 4200 + 6000 * i, IHP_2X2[1] - 5000)
        elements += [lay.gds_rect(126, 0, box), lay.gds_label(126, 25, (box[0] + 1000, box[1] + 1000), name)]
    return lay.gds_library("tt_um_hefesto_ihp", [lay.gds_cell("tt_um_hefesto_ihp", elements)])


def case_08() -> ShuttleCase:
    files = {"input/tt_um_hefesto_ihp.gds": ihp_tile_gds(),
             "input/info.yaml": text(info({"tiles": "2x2", "top_module": "tt_um_hefesto_ihp"}))}
    return ShuttleCase(
        8, ("Tiny Tapeout pin template selection", "Reproduced program prechecks"), "ihp-sg13g2 digital `2x2`",
        "template DEF, verdicts", "tt-support-tools precheck (KLayout SG13G2 DRC included)", "pending-r2",
        note=PENDING_R2, files=files)


def caravel_macro_gds() -> bytes:
    """``hefesto_macro`` (sky130 met1 to met3 block, 100 x 80 um), placed by the capture inside the golden
    empty wrapper of the Caravel root (not committed) at (1000, 1000) um."""
    elements = [lay.gds_rect(68, 20, (0, 0, 100000, 80000)), lay.gds_rect(69, 20, (10000, 10000, 90000, 70000)),
                lay.gds_rect(70, 20, (20000, 20000, 80000, 60000)), lay.gds_rect(235, 4, (0, 0, 100000, 80000))]
    return lay.gds_library("hefesto_macro", [lay.gds_cell("hefesto_macro", elements)])


GL_WRAPPER = """\
// Gate-level user_project_wrapper of TAPEOUT-SHUTTLE-{number:02d} (hand-written fixture).
module user_project_wrapper ({ports}
    input wb_clk_i,
    input wb_rst_i,
    output [2:0] user_irq
);
  hefesto_macro mprj ({conns}
    .clk(wb_clk_i),
    .rst(wb_rst_i)
  );
endmodule
"""


def gl_wrapper(number: int, with_power: bool) -> str:
    ports = "\n    inout vccd1,\n    inout vssd1," if with_power else ""
    conns = "\n    .vccd1(vccd1),\n    .vssd1(vssd1)," if with_power else ""
    return GL_WRAPPER.format(number=number, ports=ports, conns=conns)


def case_09() -> ShuttleCase:
    files = {"input/hefesto_macro.gds": caravel_macro_gds(),
             "input/verilog/gl/user_project_wrapper.v": text(gl_wrapper(9, True)),
             "input/compose.json": jtext({"base": "gds/user_project_wrapper_empty.gds.gz of the golden Caravel root",
                                          "place": [{"cell": "hefesto_macro", "at_um": [1000, 1000]}],
                                          "top": "user_project_wrapper"})}
    return ShuttleCase(
        9, ("Built-in program profiles", "Reproduced program prechecks"), "ChipFoundry wrapper export",
        "file list, verdicts",
        "cf-precheck `topcell_check`, `xor`, `illegal_cellname_check`, `klayout_zero_area` on the package",
        "pending-r2", note=PENDING_R2, files=files, decisions="(Q-TAPEOUT-19)")


def case_10() -> ShuttleCase:
    files = {"input/hefesto_macro.gds": caravel_macro_gds(),
             "input/verilog/gl/user_project_wrapper.v": text(gl_wrapper(10, False)),
             "expected/hand/error.json": jtext({"verdict": "error", "file": "verilog/gl/user_project_wrapper.v",
                                                "missing_power_pins": ["vccd1", "vssd1"],
                                                "rule": "Generated companion views: the gate-level netlist "
                                                        "contains the power pins"})}
    return ShuttleCase(
        10, ("Generated companion views",), "ChipFoundry `verilog/gl/<top>.v` without `vccd1`", "error",
        "hand-derived", "hand", note="The message text and code are PACKAGE's (R2); the hand oracle fixes the "
        "verdict and the missing pins.", files=files,
        outputs=(("expected/hand/error.json", "bytes", ()),))


WS_0P5X1 = (1936000, 5122000)  # nm: (3932 - 60) / 2 x 5122 um, gf180mcu-precheck check_size.py


def ws_chip_gds(cob: bool) -> bytes:
    """``chip_top`` of a wafer.space 0.5x1 slot: a 26 um seal ring cell (GUARD_RING_MK 167/5 and Metal1-5
    rings), PR_bndry (0/0 in this fixture's map, informative) and, for Chip-on-Board, three of the four
    identification cells (the marker is missing, TAPEOUT-SHUTTLE-12)."""
    width, height = WS_0P5X1
    ring = lay.gds_ring(167, 5, width, height, 26000)
    for layer in (34, 36, 42, 46, 81):  # Metal1, Metal2, Metal3, Metal4, Metal5
        ring += lay.gds_ring(layer, 0, width, height, 26000)
    seal = lay.gds_cell("gf180mcu_ws_sealring", ring)
    core = [lay.gds_sref("gf180mcu_ws_sealring", (0, 0)), lay.gds_rect(34, 0, (100000, 100000, 200000, 200000))]
    cells = [seal]
    if cob:
        for i, name in enumerate(("gf180mcu_ws_ip__qrcode_id", "gf180mcu_ws_ip__shuttle_id",
                                  "gf180mcu_ws_ip__project_id")):
            cells.append(lay.gds_cell(name, [lay.gds_rect(34, 0, (0, 0, 50000, 50000))]))
            core.append(lay.gds_sref(name, (300000 + 100000 * i, 300000)))
    cells.append(lay.gds_cell("chip_top", core))
    return lay.gds_library("chip_top", cells)


def case_11() -> ShuttleCase:
    files = {"input/chip_top.gds": ws_chip_gds(cob=False),
             "input/export.json": jtext({"profile": "waferspace-gf180mcu", "slot": "0p5x1", "format": "gds.gz"})}
    return ShuttleCase(
        11, ("Built-in program profiles", "Final layout assembly"), "wafer.space 0.5×1 chip, `.gds.gz`", "verdicts",
        "gf180mcu-precheck `--slot 0p5x1` CheckTopLevel, CheckSize", "pending-r2", note=PENDING_R2, files=files,
        decisions="(Q-TAPEOUT-20)")


def case_12() -> ShuttleCase:
    files = {"input/chip_top_no_marker.gds": ws_chip_gds(cob=True),
             "input/export.json": jtext({"profile": "waferspace-gf180mcu", "slot": "0p5x1", "cob": True,
                                         "complete_cob": "the four id cells at the project template's positions "
                                                         "(gf180mcu-project-template @ d99f6e1b), assembled in R2"}),
             "expected/hand/error.json": jtext({"verdict": "error", "input": "chip_top_no_marker.gds",
                                                "missing_cell": "gf180mcu_ws_ip__marker"})}
    return ShuttleCase(
        12, ("Final layout assembly",), "wafer.space CoB without marker; complete CoB",
        "error, instance counts", "gf180mcu-precheck `--cob`; hand-derived error", "pending-r2",
        note="The missing-marker error is hand-derived (expected/hand/error.json); the complete CoB is " + PENDING_R2,
        files=files, outputs=(("expected/hand/error.json", "bytes", ()),))


def ihp_opa_gds() -> bytes:
    """``OPA1234``: a small ihp-sg13g2 cell (Activ 1/0, GatPoly 5/0, Metal1 8/0, prBoundary 189/4)."""
    elements = [lay.gds_rect(1, 0, (0, 0, 20000, 10000)), lay.gds_rect(5, 0, (9000, -1000, 11000, 11000)),
                lay.gds_rect(8, 0, (0, 12000, 20000, 14000)), lay.gds_rect(189, 4, (-2000, -2000, 22000, 16000))]
    return lay.gds_library("OPA1234", [lay.gds_cell("OPA1234", elements)])


def case_13() -> ShuttleCase:
    files = {"input/OPA1234.gds": ihp_opa_gds(),
             "input/gen_structure.json": jtext({"argv": ["IHP", "OPA"], "random_digits": "1234",
                                                "network": "none (the generator falls back to its local "
                                                           "ip-categories.json, TRL-templates/ and workflows/)"})}
    return ShuttleCase(
        13, ("IHP Open-Silicon-MPW metadata",), "IHP export `IHP__OPA1234`",
        "tree (paths), `doc/info.json` keys and merged values",
        "Open-Silicon-MPW `gen_structure.py` run for the same name in CI", "capture-r1",
        note="R1 captures the generator's tree and doc/info.json; Hefesto's export of the same name is " + PENDING_R2,
        files=files, outputs=(("expected/program/tree.txt", "bytes", ()), ("expected/program/info.json", "bytes", ())),
        decisions="(Q-TAPEOUT-18, Q-TAPEOUT-31)")


def package_fixture() -> dict[str, bytes]:
    """A hand-assembled Tiny Tapeout package (the dry-run input of the shuttle-validate step)."""
    top = "tt_um_hefesto_inv"
    gds = lay.gds_library(top, [lay.gds_cell(top, [lay.gds_rect(235, 4, (0, 0, 161000, 111520)),
                                                   lay.gds_rect(68, 20, (20000, 20000, 21400, 21600))])])
    lef = (f'VERSION 5.7 ;\nBUSBITCHARS "[]" ;\nDIVIDERCHAR "/" ;\nMACRO {top}\n  CLASS BLOCK ;\n'
           f"  ORIGIN 0 0 ;\n  SIZE 161.000 BY 111.520 ;\nEND {top}\nEND LIBRARY\n")
    verilog = (f"`default_nettype none\nmodule {top} (\n    input  wire [7:0] ui_in,\n    output wire [7:0] uo_out,\n"
               "    input  wire [7:0] uio_in,\n    output wire [7:0] uio_out,\n    output wire [7:0] uio_oe,\n"
               "    input  wire       ena,\n    input  wire       clk,\n    input  wire       rst_n\n);\nendmodule\n")
    base = "input/package/"
    return {base + "info.yaml": text(info()), base + f"gds/{top}.gds": gds, base + f"lef/{top}.lef": text(lef),
            base + "src/project.v": text(verilog), base + "docs/info.md": text("## How it works\n\nInverters.\n")}


def case_14() -> ShuttleCase:
    return ShuttleCase(
        14, ("Package layout templates",), "TAPEOUT-SHUTTLE-06 package (R1: a hand-assembled Tiny Tapeout package)",
        "`MANIFEST.sha256` (bytes)", "coreutils `sha256sum` over the sorted file list", "capture-r1",
        note="R1 captures the manifest of the hand-assembled package input/package/; the re-capture over "
             "Hefesto's TAPEOUT-SHUTTLE-06 package is R2 task 8.6.",
        files=package_fixture(), outputs=(("expected/program/MANIFEST.sha256", "bytes", ()),))


def case_15() -> ShuttleCase:
    files = {"input/source.json": jtext({"package_of": f"{PREFIX}06", "zip": "tt_um_hefesto_inv.zip"})}
    return ShuttleCase(
        15, ("Package layout templates",), "`.zip` of TAPEOUT-SHUTTLE-06", "archive bytes",
        "Python `zipfile` listing and extraction compared with the folder; byte identity across three runs and "
        "the three CI platforms", "pending-r2", note=PENDING_R2, files=files, decisions="(Q-TAPEOUT-28)")


def case_16() -> ShuttleCase:
    files = {"input/readiness.json": jtext({
        "profile": "ihp-openmpw", "signoff_port": "stub (every item not-run, never ready, Q-TAPEOUT-25)",
        "unverified": ["die-area limit"], "cli": ["--shuttle tinytapeout-sky130A -o out/ (stub port): exit 1",
                                                   "--shuttle no-such-profile -o out/: exit 2"]}),
        "expected/hand/exit_status.json": jtext({"written_not_ready": 1, "nothing_written": 2,
                                                 "written_and_valid": 0})}
    return ShuttleCase(
        16, ("Submission readiness summary", "Shuttle export command", "Program sources and verification"),
        "readiness with the stub sign-off port and an unverified IHP fact; `hefesto-cli --shuttle` exit statuses",
        "summary text, exit status", "hand-derived (informative text)", "pending-r2",
        note="The exit statuses are hand-derived from the spec (expected/hand/exit_status.json); the summary text "
             "is " + PENDING_R2, files=files, outputs=(("expected/hand/exit_status.json", "bytes", ()),),
        decisions="(Q-TAPEOUT-15, Q-TAPEOUT-25)")


def all_cases() -> list[ShuttleCase]:
    return [case_01(), case_02(), case_03(), case_04(), case_05(), case_06(), case_07(), case_08(), case_09(),
            case_10(), case_11(), case_12(), case_13(), case_14(), case_15(), case_16()]


# --- writing --------------------------------------------------------------------------------------------

def toml_str(value: str) -> str:
    return json.dumps(value, ensure_ascii=False)


def manifest(case: ShuttleCase) -> str:
    lines = ["# SPDX-License-Identifier: Apache-2.0", "# Copyright 2026 The Hefesto Authors",
             "# Written by tools/golden/authoring/shuttle_cases.py; do not edit.", "schema = 1",
             f"id = {toml_str(case.id)}", 'area = "TAPEOUT"', f"capability = {toml_str(CAPABILITY)}",
             f"requirements = [{', '.join(toml_str(r) for r in case.requirements)}]",
             f"oracle = {toml_str(case.oracle)}", f"status = {toml_str(case.status)}"]
    if case.note:
        lines.append(f"note = {toml_str(case.note)}")
    for path, comparator, masks in case.outputs:
        lines += ["", "[[outputs]]", f"path = {toml_str(path)}", f"comparator = {toml_str(comparator)}",
                  f"masks = [{', '.join(toml_str(m) for m in masks)}]"]
    return "\n".join(lines) + "\n"


def case_files(case: ShuttleCase) -> dict[Path, bytes]:
    root = CASES_DIR / case.id
    out = {root / "shuttle.toml": text(manifest(case))}
    out.update({root / rel: data for rel, data in case.files.items()})
    return out


def cases_row(case: ShuttleCase) -> str:
    reqs = "; ".join(case.requirements) + (f" {case.decisions}" if case.decisions else "")
    return f"| {case.id} | {CAPABILITY} | {case.inputs_md} | {case.captures_md} | {reqs} |"


_OWNED_ROW = re.compile(rf"^\| (?:PKG-\d+|{PREFIX}\d+) \|")


def cases_md(current: str, cases: list[ShuttleCase]) -> str:
    """CASES.md with the PKG-01..08 (or earlier TAPEOUT-SHUTTLE) rows replaced, in place, by ``cases``."""
    lines = current.split("\n")
    owned = [i for i, line in enumerate(lines) if _OWNED_ROW.match(line)]
    if not owned:
        raise SystemExit(f"{CASES_MD}: no PKG-* or {PREFIX}* row to replace")
    if owned != list(range(owned[0], owned[-1] + 1)):
        raise SystemExit(f"{CASES_MD}: the PKG/{PREFIX} rows are not one block")
    return "\n".join(lines[:owned[0]] + [cases_row(c) for c in cases] + lines[owned[-1] + 1:])


def check_requirements(cases: list[ShuttleCase]) -> None:
    headings = set(re.findall(r"^### Requirement: (.+?)\s*$", SPEC.read_text(encoding="utf-8"), re.MULTILINE))
    for case in cases:
        unknown = [r for r in case.requirements if r not in headings]
        if unknown:
            raise SystemExit(f"{case.id}: not a requirement of {CAPABILITY}: {unknown}")


def planned_writes(cases: list[ShuttleCase]) -> dict[Path, bytes]:
    writes: dict[Path, bytes] = {}
    for case in cases:
        writes.update(case_files(case))
    writes[CASES_MD] = text(cases_md(CASES_MD.read_text(encoding="utf-8"), cases))
    return writes


def stale_files(cases: list[ShuttleCase]) -> list[Path]:
    """Authored files of the cases that no spec writes any more (input/ and expected/hand/ only)."""
    wanted = {path for case in cases for path in case_files(case)}
    stale = []
    for case in cases:
        root = CASES_DIR / case.id
        for sub in ("input", "expected/hand"):
            stale += [p for p in sorted((root / sub).rglob("*")) if p.is_file() and p not in wanted]
    return stale


def dispatch_command(cases: list[ShuttleCase]) -> str:
    """Mode verify on one hand-derived case keeps the other jobs short (nothing is re-run); the
    shuttle-validate job captures every case whose status is ``capture-r1`` (input ``all``)."""
    ids = [c.id for c in cases if c.status == "capture-r1"]
    return ("gh workflow run golden-capture.yml --ref <branch> -f mode=verify "
            f"-f cases=tests/golden/NETLIST/cases/NL-CHK-01 -f shuttle-validate=all  # {' '.join(ids)}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--check", action="store_true", help="exit 1 if a write would change a file")
    parser.add_argument("--dispatch", action="store_true", help="print the golden-capture.yml dispatch command")
    args = parser.parse_args(argv)
    cases = all_cases()
    check_requirements(cases)
    if args.dispatch:
        print(dispatch_command(cases))
        return 0
    writes = planned_writes(cases)
    changed = [p for p, data in writes.items() if not p.is_file() or p.read_bytes() != data]
    stale = stale_files(cases)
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

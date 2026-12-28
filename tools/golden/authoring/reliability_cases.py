#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the RELIABILITY golden cases of tests/golden/RELIABILITY/CASES.md (openspec/changes/m10-reliability
design D15, task 12.1).

The four reliability capabilities are native: Magic has no EM or IR-drop analysis. Three kinds of case are
written under ``tests/golden/RELIABILITY/cases/<id>/``:

Network cases (gate G1-NET: REL-IR-06, REL-IR-18)
    Magic 8.3.694 and hefesto-cli both run ``input/commands.tcl`` (authoring/tclcase.py): ``extract all``,
    then ``extresist simplify off``, ``extresist extout on`` and ``extresist all``; every ``.ext`` and
    ``.res.ext`` the run writes is collected (authoring/m7_capture.py M7_COLLECT). The cells are written here
    as ``.mag`` files. REL-IR-06 runs on the min tech ``restest`` of the NL-RES cases (rescmd_cases.py): a
    VPWR metal1 strap of three tiles (stacked, each with its own width, so the corner-stitched plane keeps
    three tiles), a load at its top and an isolated metal2 island with two loads. REL-IR-18 runs on sky130A
    (the PDK rc file): a VPWR strap of two stacked metal1 tiles with a via1 to metal2. NETWORK's replay test
    (m10-reliability task 4.4) reads the captured ``.res.ext`` for the resistor counts, values, widths and
    cut counts; hefesto-cli's replay of the same script checks that its own ``extresist`` output is unchanged.
Solver and INV-CHAIN cases (gate G1-SPICE: REL-IR-01..05, -07, -10, -15, -17)
    Tool ``ngspice``: ``input/run.sh`` runs the reference ngspice of the capture image exactly as the SIM cases
    do (sim_cases.py PROLOGUE: one fresh batch process per deck, ``stdbuf -oL``, a ``.spiceinit`` with the PDK
    init commands and ``setseed 1``). ``input/<deck>.cir`` is the network as R, C, V and I cards (what SOLVER's
    replay test feeds to Hefesto's solver) and ``input/ref/<deck>.cir`` the same deck with its control block
    (``.op``; ``.tran`` with ``method=gear maxord=1`` for backward Euler or ``method=trap``). The dynamic
    decks keep ngspice's own time points (no ``interp``): the replay test integrates on the raw file's time
    vector, so both sides take the same steps. The INV-CHAIN cases first build and extract the chain with
    Magic and the PDK rc file (``input/inv_chain_build.tcl``: paint commands in microns, then ``save``),
    netlist it with the forced ``ext2spice`` settings of simulation-netlist-preparation (sim_cases.FORCED,
    mode ``c``), and run a 10 ns transient with a 1 GHz input and ``.option savecurrents`` per PDK.
Hand-oracle cases (REL-EMR-04, -05, -08, REL-IR-20)
    ``capture_blocked``: the oracle is the spec text. ``README.md`` holds it, ``input/oracle.json`` the same
    as data, and the input files are the rule files and the current-table recipe the RULES and limit tests
    read. REL-IR-20's inputs are over the limits (a table of 1 000 001 rows, a rule file over 1 MiB), so the
    case holds a recipe (``input/limits.json``) the test expands, not the files.

The Hefesto side of the captured cases is a C++ replay test named by ``[hefesto] replayed_by`` (SOLVER 5.6,
NETWORK 4.4, IR 6.7 in tasks.md), except the network cases, which hefesto-cli also replays as scripts.

Usage:
    python3 tools/golden/authoring/reliability_cases.py              # write every case (never expected/)
    python3 tools/golden/authoring/reliability_cases.py --check      # fail when the committed files differ
    python3 tools/golden/authoring/reliability_cases.py --list       # case ids with their gate
    python3 tools/golden/authoring/reliability_cases.py --out DIR    # write the cases under DIR instead
    python3 tools/golden/authoring/reliability_cases.py --dispatch   # the golden-capture.yml dispatch command
    python3 tools/golden/authoring/reliability_cases.py --ci-capture cases.txt --gate G1-NET --image hefesto-golden:ci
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
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import rescmd_cases  # noqa: E402  (the restest min tech of the NL-RES cases)
import sim_cases as sc  # noqa: E402  (the reference ngspice driver of the SIM cases)
import tclcase  # noqa: E402
from casegen import GOLDEN, HEADER, REPO, _output_block, _toml_list, _toml_str  # noqa: E402
from m7_capture import M7_COLLECT  # noqa: E402
from tclcase import TclCase, lines, p  # noqa: E402

DRIVER = "reliability_cases.py"
AREA = "RELIABILITY"
CASES = GOLDEN / AREA / "cases"
GATES = ("G1-NET", "G1-SPICE")

IR = "reliability-ir-drop"
EMR = "reliability-em-rules"

# The C++ replay tests of tasks.md (the Hefesto side of each captured case).
SOLVER_REPLAY = "pending: the SOLVER replay test of m10-reliability task 5.6 (input/<deck>.cir against expected/)"
NETWORK_REPLAY = "pending: the NETWORK replay test of m10-reliability task 4.4 (the analysis network against the .res.ext)"
IR_REPLAY = "pending: the IR replay test of m10-reliability task 6.7 (sim static and dynamic on the captured job)"
DEVCUR_REPLAY = "pending: the DEVCUR check of m10-reliability task 7.x (each bundled map's vectors in vectors-<pdk>.txt)"
RULES_REPLAY = "tests/unit/reliability/rules/golden_inputs_test.cpp (the files of input/; tag [golden:<case>])"
LIMITS_REPLAY = "pending: the input-limit tests of m10-reliability design D16 (input/limits.json expanded)"


# ---- solver decks (G1-SPICE) ----------------------------------------------------------------------------

def lad_body(load: str = "10m", rs: str = "") -> str:
    """The two-node ladder LAD: a 1.8 V source at node n0 (through R_s when given), 1 ohm n0-n1 and n1-n2, the
    loads as DC current sources from each node to ground."""
    source = ["V0 src 0 1.8", f"Rs src n0 {rs}"] if rs else ["V0 n0 0 1.8"]
    return "\n".join([*source, "R01 n0 n1 1", "R12 n1 n2 1", f"I1 n1 0 {load}", f"I2 n2 0 {load}", ".op"])


LAD_ECHOES = [("v_n0", "v(n0)"), ("v_n1", "v(n1)"), ("v_n2", "v(n2)"), ("i_r01", "(v(n0)-v(n1))/1"),
              ("i_r12", "(v(n1)-v(n2))/1")]


def mesh_node(i: int, j: int) -> str:
    return f"n_{i}_{j}"


def mesh10_body(size: int = 10) -> str:
    """MESH10: a size x size mesh of 0.1 ohm resistors, 1.2 V at the corner n_0_0, 1 mA loads at every node."""
    cards = ["V0 n_0_0 0 1.2"]
    for i in range(size):
        for j in range(size):
            if j + 1 < size:
                cards.append(f"Rh_{i}_{j} {mesh_node(i, j)} {mesh_node(i, j + 1)} 0.1")
            if i + 1 < size:
                cards.append(f"Rv_{i}_{j} {mesh_node(i, j)} {mesh_node(i + 1, j)} 0.1")
    cards += [f"I_{i}_{j} {mesh_node(i, j)} 0 1m" for i in range(size) for j in range(size)]
    return "\n".join([*cards, ".op"])


# The RC step of "RC step response with backward Euler": 1.8 V through 1 ohm to node n1, C = 1 nF, a load of 0 at
# t = 0 rising to 10 mA at t = h = 0.1 ns and held, through the 0 V sense source Vl (i(vl) is the load current at
# every time point). The step is bounded by tmax = h; the replay test integrates on the raw file's time points.
RC_METHODS = {"rc_be": ".options method=gear maxord=1", "rc_trap": ".options method=trap"}


def rc_body(method: str) -> str:
    return "\n".join(["V0 src 0 1.8", "R1 src n1 1", "C1 n1 0 1n", "Vl n1 nl 0", "I1 nl 0 PWL(0 0 0.1n 10m)",
                      RC_METHODS[method], ".tran 0.1n 5n 0 0.1n"])


# REL-IR-10: the window average of samples 0, 20, 20, 0 mA at 0..3 ns (a PWL load through the sense source Vl).
WINDOW_BODY = "\n".join(["V0 a 0 1", "Vl a b 0", "I1 b 0 PWL(0 0 1n 20m 2n 20m 3n 0)", ".tran 1n 3n"])


@dataclass
class SpiceCase:
    id: str
    capability: str
    requirements: list[str]
    description: str
    decks: list[sc.Deck] = field(default_factory=list)      # networks: input/<name>.cir and input/ref/<name>.cir
    templates: list[sc.Deck] = field(default_factory=list)  # INV-CHAIN testbenches (input/ref/<name>.cir, @XDUT@)
    run: list[str] = field(default_factory=list)            # run.sh body
    outputs: list[tuple[str, str, str, list[str]]] = field(default_factory=list)
    files: dict[str, str] = field(default_factory=dict)
    pdks: list[str] = field(default_factory=list)           # sim_cases PDK keys (ngspice sets): sky130, gf180, ihp
    magic: list[str] = field(default_factory=list)          # PDK variants Magic builds INV-CHAIN on
    replayed_by: str = SOLVER_REPLAY
    timeout_s: int = 900
    gate: str = "G1-SPICE"


def network_case(case_id: str, requirements: list[str], description: str, decks: list[sc.Deck]) -> SpiceCase:
    """A solver case: each deck run once by the reference ngspice; raw files, values, exit statuses."""
    outputs = [sc.raw_out(f"{d.name}.raw") for d in decks] + [sc.VALUES, sc.MESSAGES, sc.EXITS]
    return SpiceCase(case_id, IR, requirements, description, decks, run=[sc.ng(d.name, d.name) for d in decks],
                     outputs=outputs)


def solver_cases() -> list[SpiceCase]:
    end = sc.END
    rc_echoes = [("v_n1_end", f"v(n1)[{end}]"), ("t_end", f"time[{end}]"), ("points", "length(time)")]
    return [
        network_case("REL-IR-01", ["Static analysis", "Branch currents"],
                     "LAD fed to the solver: V(1) = 1.780, V(2) = 1.770; branch currents 20 and 10 mA; reference "
                     "ngspice .op of the same R, V and I cards.",
                     [sc.Deck("lad", lad_body(), ["op1"], echoes=LAD_ECHOES)]),
        network_case("REL-IR-02", ["Grid solver"],
                     "LAD with R_s = 0.5 ohm: V(0) = 1.790 and dV(2) = 40 mV; reference ngspice .op.",
                     [sc.Deck("lad_rs", lad_body(rs="0.5"), ["op1"], echoes=LAD_ECHOES)]),
        network_case("REL-IR-03", ["Drop budget and violations"],
                     "LAD with 40 mA loads: dV(2) = 120 mV against the 90 mV static budget (REL-IR-010); "
                     "reference ngspice .op.",
                     [sc.Deck("lad_40m", lad_body(load="40m"), ["op1"], echoes=LAD_ECHOES)]),
        network_case("REL-IR-04", ["Grid solver", "Accuracy targets"],
                     "MESH10 (10 x 10 mesh of 0.1 ohm, 1.2 V at corner n_0_0, 1 mA at all 100 nodes): every node "
                     "voltage from reference ngspice .op; Hefesto's drops within max(1 uV, 1e-6 x max drop).",
                     [sc.Deck("mesh10", mesh10_body(), ["op1"],
                              echoes=[("v_corner", "v(n_9_9)"), ("drop_max", "1.2-v(n_9_9)")])]),
        network_case("REL-IR-05", ["Dynamic analysis", "Accuracy targets"],
                     "One node, 1 ohm to 1.8 V, C = 1 nF, a 10 mA load step, h = 0.1 ns over 5 ns: reference "
                     "ngspice .tran with method=gear maxord=1 (backward Euler) and method=trap; Hefesto on the "
                     "same time points within max(1 uV, 1e-4 x max drop).",
                     [sc.Deck(m, rc_body(m), ["tran1"], echoes=[(f"{m}_{n}", e) for n, e in rc_echoes])
                      for m in RC_METHODS]),
        network_case("REL-IR-10", ["Static analysis"],
                     "Window average of the load samples 0, 20, 20, 0 mA at 0..3 ns: 13.333 mA (reference "
                     "ngspice: the trapezoidal average of i(vl) over [0, 3 ns]).",
                     [sc.Deck("window", WINDOW_BODY, ["tran1"], control=["run", "meas tran iavg avg i(vl) from=0 to=3n"],
                              echoes=[("iavg", "iavg")])]),
    ]


# ---- INV-CHAIN (G1-SPICE) -------------------------------------------------------------------------------

@dataclass(frozen=True)
class Pdk:
    """The layer names and device values of one PDK for INV-CHAIN (canonical Magic type names of its tech)."""
    variant: str
    key: str            # sim_cases PDK key: the ngspice data set and init commands
    lib: str            # the model library lines of the reference deck
    vdd: str            # the PDK's own core supply, V
    length: int         # gate length, nm
    local: str          # the routing layer the diffusion and poly contacts reach
    local_via: str      # the contact from `local` to metal1 ("" when local is metal1)
    polycont: str


PDKS = {
    "sky130A": Pdk("sky130A", "sky130", sc.SKY130_LIB.format(corner="tt"), "1.8", 150, "locali", "viali",
                   "polycont"),
    "gf180mcuD": Pdk("gf180mcuD", "gf180", sc.GF180_LIB.format(corner="typical"), "3.3", 280, "metal1", "",
                     "polycontact"),
    "ihp-sg13g2": Pdk("ihp-sg13g2", "ihp", sc.IHP_LIB.format(corner="mos_tt"), "1.2", 130, "metal1", "",
                      "polycont"),
}
STAGES = 8
PITCH = 2000        # nm between stages
TAP_X = STAGES * PITCH


def stage_shapes(pdk: Pdk, k: int) -> list[tuple[str, tuple[int, int, int, int]]]:
    """Stage k of the chain in paint order (nm): diffusions, the gate column, the transistors, local wires."""
    x, gate = k * PITCH, pdk.length
    g0, g1 = x + 500, x + 500 + gate
    out_end = x + PITCH + 550 + gate if k + 1 < STAGES else x + 1300 + gate
    return [("ndiff", (x, 1000, x + 1000 + gate, 2000)), ("pdiff", (x, 3000, x + 1000 + gate, 5000)),
            ("poly", (g0, 800, g1, 5200)), ("nmos", (g0, 1000, g1, 2000)), ("pmos", (g0, 3000, g1, 5000)),
            (pdk.local, (x + 100, 0, x + 400, 1900)), (pdk.local, (x + 100, 3100, x + 400, 6000)),
            (pdk.local, (g1 + 100, 1100, g1 + 400, 4900)), (pdk.local, (g1 + 100, 2300, out_end, 2700))]


def stage_contacts(pdk: Pdk, k: int) -> list[tuple[str, tuple[int, int, int, int]]]:
    """Stage k's contacts (painted after the wires, so each contact replaces what lies under it)."""
    x, gate = k * PITCH, pdk.length
    g1 = x + 500 + gate
    out = [("ndiffc", (x + 100, 1100, x + 400, 1900)), ("ndiffc", (g1 + 100, 1100, g1 + 400, 1900)),
           ("pdiffc", (x + 100, 3100, x + 400, 4900)), ("pdiffc", (g1 + 100, 3100, g1 + 400, 4900)),
           (pdk.polycont, (x + 250, 2300, x + 550 + gate, 2700)),
           ("via1", (x + 1500, 100, x + 1800, 400)), ("via1", (x + 1500, 5600, x + 1800, 5900))]
    if pdk.local_via:
        out += [(pdk.local_via, (x + 100, 100, x + 400, 400)), (pdk.local_via, (x + 100, 5600, x + 400, 5900))]
    return out


def chain_frame(pdk: Pdk) -> list[tuple[str, tuple[int, int, int, int]]]:
    """Wells, the input wire, the metal1 rails, the metal2 straps and pads."""
    right = TAP_X + 1000
    return [("pwell", (-1000, -500, right, 2600)), ("nwell", (-1000, 2600, right, 6500)),
            (pdk.local, (-1000, 2300, 550 + pdk.length, 2700)),
            ("metal1", (-3000, 0, right, 500)), ("metal1", (-3000, 5500, right, 6000)),
            ("metal2", (-3000, 0, right, 500)), ("metal2", (-3000, 5500, right, 6000)),
            ("metal2", (-3000, -2000, -1000, 500)), ("metal2", (-3000, 5500, -1000, 7500))]


def tap_shapes(pdk: Pdk) -> list[tuple[str, tuple[int, int, int, int]]]:
    """The substrate and well taps after the last stage, tied to VSS and VDD."""
    x = TAP_X
    out = [("psubdiff", (x, 1000, x + 500, 2000)), ("nsubdiff", (x, 3000, x + 500, 5000)),
           (pdk.local, (x + 100, 0, x + 400, 1900)), (pdk.local, (x + 100, 3100, x + 400, 6000)),
           ("psubdiffcont", (x + 100, 1100, x + 400, 1900)), ("nsubdiffcont", (x + 100, 3100, x + 400, 4900))]
    if pdk.local_via:
        out += [(pdk.local_via, (x + 100, 100, x + 400, 400)), (pdk.local_via, (x + 100, 5600, x + 400, 5900))]
    return out


def um(nm: int) -> str:
    """A length in nm as Magic's micron value (``1.25um``)."""
    return f"{nm / 1000:.3f}".rstrip("0").rstrip(".") + "um"


def box(rect: tuple[int, int, int, int]) -> str:
    return "box values " + " ".join(um(v) for v in rect)


# (name, layer, rect, port use); the ports are numbered in this order.
def chain_labels(pdk: Pdk) -> list[tuple[str, str, tuple[int, int, int, int], str]]:
    last = (STAGES - 1) * PITCH + 1100 + pdk.length
    return [("in", pdk.local, (-1000, 2300, -800, 2700), "signal"),
            ("out", pdk.local, (last, 2300, last + 200, 2700), "signal"),
            ("VDD", "metal2", (-3000, 5500, -1000, 7500), "power"),
            ("VSS", "metal2", (-3000, -2000, -1000, 500), "ground")]


def build_script(pdk: Pdk) -> str:
    """input/inv_chain_build.tcl: INV-CHAIN painted in microns into cell inv_chain, then saved."""
    shapes = chain_frame(pdk) + [s for k in range(STAGES) for s in stage_shapes(pdk, k)]
    shapes += [s for k in range(STAGES) for s in stage_contacts(pdk, k)] + tap_shapes(pdk)
    out = [f"# INV-CHAIN on {pdk.variant}: {STAGES} inverters, a metal1/metal2 supply grid, VDD/VSS pads.",
           f"# Generated by tools/golden/authoring/{DRIVER}; both tools source it (paint order matters).",
           "drc off", "load inv_chain"]
    for layer, rect in shapes:
        out += [box(rect), f"paint {layer}"]
    for number, (name, layer, rect, use) in enumerate(chain_labels(pdk), 1):
        out += [box(rect), f"label {name} center {layer}", f"port make {number}", f"port use {use}",
                "port class bidirectional" if use != "signal" else f"port class {'input' if name == 'in' else 'output'}"]
    return "\n".join(out + ["save inv_chain"]) + "\n"


def dut_script(pdk: Pdk) -> str:
    """input/dut-<variant>.tcl: build, extract and netlist INV-CHAIN (forced settings, mode c) into /work/out."""
    v = pdk.variant
    out = [f"# Generated by tools/golden/authoring/{DRIVER}: INV-CHAIN on {v}, its DUT netlist (mode c).",
           f"source /work/input/inv_chain_build-{v}.tcl", "select top cell",
           'catch {extract all} r; puts "extract: $r"', *(f"catch {{ext2spice {s}}}" for s in sc.FORCED + sc.MODE["c"]),
           'catch {ext2spice inv_chain} r; puts "ext2spice: $r"',
           f"catch {{file rename -force inv_chain.spice /work/out/inv_chain-{v}.spice}} r",
           f"catch {{file copy -force inv_chain.mag /work/out/inv_chain-{v}.mag}} r", "quit -noprompt"]
    return "\n".join(out) + "\n"


PDK_MAGIC = """# pdk_magic <variant>: headless Magic with the PDK's rc file in /work/dut-<variant>, on input/dut-<variant>.tcl
pdk_magic() {
  v=$1
  mkdir -p "/work/dut-$v"
  (cd "/work/dut-$v" && PDK_ROOT=/work/input/pdk PDK="$v" magic -dnull -noconsole \\
    -rcfile "/work/input/pdk/$v/libs.tech/magic/$v.magicrc" "/work/input/dut-$v.tcl") > "/work/runs/magic-$v.log" 2>&1
  echo "== magic $v: exit $?"; cat "/work/runs/magic-$v.log"
}
"""
DUT_HELPERS = sc.MAGIC_HELPERS[sc.MAGIC_HELPERS.index("# dutinc"):]
BINDS = "in=in out=out VDD=vdd VSS=vss"


def chain_template(pdk: Pdk) -> sc.Deck:
    """The testbench of INV-CHAIN on ``pdk``: a 1 GHz input for 10 ns, device currents saved, output every 10 ps."""
    v, vdd = pdk.variant, pdk.vdd
    body = "\n".join([pdk.lib, f".include /work/out/inv_chain-{v}.inc", ".option savecurrents", ".option interp",
                      f"Vdd vdd 0 {vdd}", "Vss vss 0 0", f"Vin in 0 PULSE(0 {vdd} 0 50p 50p 450p 1n)", "@XDUT@",
                      "Cl out 0 10f", ".save all", ".tran 10p 10n"])
    name = f"tb_{pdk.key}"
    return sc.Deck(name, body, ["tran1"], raw=f"tran-{v}.raw", control=["run", "display",
                   "meas tran ivdd_avg avg i(vdd)", "meas tran ivss_avg avg i(vss)"],
                   echoes=[(f"ivdd_avg_{pdk.key}", "ivdd_avg"), (f"ivss_avg_{pdk.key}", "ivss_avg")])


def chain_run(pdk: Pdk) -> list[str]:
    """run.sh lines: Magic builds and netlists the chain, then the reference run of its testbench."""
    v, deck = pdk.variant, f"tb_{pdk.key}"
    return [f"pdk_magic {v}", f"[ -f out/inv_chain-{v}.spice ] || echo 'inv_chain-{v}.spice: not written' >> out/messages.txt",
            f"dutinc out/inv_chain-{v}.spice out/inv_chain-{v}.inc",
            f'tb {deck} "$(xdut out/inv_chain-{v}.inc inv_chain {BINDS})" tran_{pdk.key}',
            sc.ng(f"tran_{pdk.key}", f"tran_{pdk.key}", pdk.key),
            f"sed -n 's/^  *\\([^ ][^:]*[^ ]\\) *: .*/\\1/p' runs/tran_{pdk.key}.log | sort > out/vectors-{v}.txt"]


def chain_case(case_id: str, requirements: list[str], description: str, variants: list[str], raw: bool,
               replayed_by: str) -> SpiceCase:
    """An INV-CHAIN case on ``variants``: the vector lists always; with ``raw`` the raw files and netlists too."""
    pdks = [PDKS[v] for v in variants]
    case = SpiceCase(case_id, IR, requirements, description, templates=[chain_template(p) for p in pdks],
                     pdks=[p.key for p in pdks], magic=variants, replayed_by=replayed_by, timeout_s=1800)
    for pdk in pdks:
        case.run += chain_run(pdk)
        case.files[f"inv_chain_build-{pdk.variant}.tcl"] = build_script(pdk)
        case.files[f"dut-{pdk.variant}.tcl"] = dut_script(pdk)
        case.outputs.append(sc.text_out(f"vectors-{pdk.variant}.txt"))
        if raw:
            case.outputs += [sc.text_out(f"inv_chain-{pdk.variant}.spice"),
                             (f"inv_chain-{pdk.variant}.mag", f"out/inv_chain-{pdk.variant}.mag", "bytes",
                              ["mag-timestamp"]), sc.raw_out(f"tran-{pdk.variant}.raw")]
    case.outputs += [sc.VALUES, sc.MESSAGES, sc.EXITS]
    return case


def chain_cases() -> list[SpiceCase]:
    return [
        chain_case("REL-IR-07", ["Load current sources", "Static analysis", "Dynamic analysis",
                                 "Reliability run storage"],
                   "INV-CHAIN on sg13g2 (8 inverters, metal1/metal2 grid, VDD/VSS pads), 1 GHz input for 10 ns with "
                   "device currents saved: the captured job that sim static and dynamic IR runs read.",
                   ["ihp-sg13g2"], True, IR_REPLAY),
        chain_case("REL-IR-15", ["Load current sources"],
                   "INV-CHAIN on sky130A, sg13g2 and gf180mcuD, reference ngspice .tran with .option savecurrents: "
                   "the saved vector list per PDK, where every vector a bundled device-current map names must be.",
                   ["sky130A", "ihp-sg13g2", "gf180mcuD"], False, DEVCUR_REPLAY),
        chain_case("REL-IR-17", ["Static analysis", "Dynamic analysis", "Reliability run storage"],
                   "INV-CHAIN on gf180mcuD and sky130A (each PDK's own supply), 1 GHz input for 10 ns with device "
                   "currents saved: the captured jobs that sim static and dynamic IR runs read.",
                   ["gf180mcuD", "sky130A"], True, IR_REPLAY),
    ]


# ---- writing the ngspice cases --------------------------------------------------------------------------

def run_script(case: SpiceCase) -> str:
    text = sc.PROLOGUE.format(id=case.id, driver=f"tools/golden/authoring/{DRIVER}")
    text = text.replace("m9-lvs-simulation design D19", "m10-reliability design D15")
    if case.magic:
        text += PDK_MAGIC + DUT_HELPERS
    if "ihp" in case.pdks:
        text += sc.osdi_lines()
    return text + "\n".join(case.run) + "\nexit 0\n"


def _pdk_magic_externals(variants: list[str]) -> list[dict]:
    return [tclcase._pdk_input(v, "libs.tech/magic") for v in variants]


def spice_toml(case: SpiceCase) -> str:
    lines_ = [HEADER.rstrip("\n"), "#", f"# {case.id} ({AREA}/CASES.md). Inputs only: expected/ is written by capture.py "
              "in CI", f"# (golden-capture.yml, gate {case.gate}). Generated by tools/golden/authoring/{DRIVER}.", "",
              "schema = 1", f"id = {_toml_str(case.id)}", f"area = {_toml_str(AREA)}",
              f"capability = {_toml_str(case.capability)}", f"requirements = {_toml_list(case.requirements)}",
              'tool = "ngspice"', f"description = {_toml_str(case.description)}",
              f"provenance = {_toml_list(['hefesto', *(sc.PDK_PROVENANCE[k] for k in case.pdks)])}", "",
              "[reference]", 'argv = ["sh", "/work/input/run.sh"]', "allow_nonzero_exit = true",
              f"timeout_s = {case.timeout_s}", "", "[hefesto]", f"replayed_by = {_toml_str(case.replayed_by)}"]
    text = "\n".join(lines_) + "\n"
    externals = [e for key in case.pdks for e in sc.PDK_EXTERNAL[key]] + _pdk_magic_externals(case.magic)
    for ext in externals:
        text += "\n[[external]]\n" + "".join(f"{k} = {_toml_str(v)}\n" for k, v in ext.items())
    for name, source, comparator, masks in case.outputs:
        text += _output_block(name, source, comparator, masks)
    return text


def template_deck(case_id: str, deck: sc.Deck) -> str:
    """An INV-CHAIN testbench template: the reference deck with @XDUT@ (run.sh tb writes the run's deck)."""
    title = f"* {case_id} reference testbench {deck.name}: INV-CHAIN with device currents saved"
    return f"{title}\n{sc.DECK_HEADER}{deck.body.rstrip()}\n" + "\n".join(sc.control(deck)) + "\n.end\n"


def spice_files(case: SpiceCase) -> dict[str, str]:
    files = {"case.toml": spice_toml(case), "input/run.sh": run_script(case)}
    for deck in case.decks:
        files[f"input/{deck.name}.cir"] = sc.hefesto_deck(case.id, deck)
        files[f"input/ref/{deck.name}.cir"] = sc.reference_deck(case.id, deck)
    for deck in case.templates:
        files[f"input/ref/{deck.name}.cir"] = template_deck(case.id, deck)
    files.update({f"input/{name}": text for name, text in case.files.items()})
    return files


# ---- network cases (G1-NET) -----------------------------------------------------------------------------

def mag_text(tech: str, layers: dict[str, list[tuple[int, int, int, int]]], labels: list[str],
             magscale: str = "") -> str:
    out = ["magic", f"tech {tech}", *([f"magscale {magscale}"] if magscale else []), "timestamp 100"]
    for layer, rects in layers.items():
        out += [f"<< {layer} >>", *(f"rect {x1} {y1} {x2} {y2}" for x1, y1, x2, y2 in rects)]
    return "\n".join([*out, "<< labels >>", *labels, "<< end >>"]) + "\n"


def load_column(x: int, y: int) -> dict[str, list[tuple[int, int, int, int]]]:
    """A restest nfet load whose upper diffusion contact sits at (x, y): ndc, ndiff, nfet, ndiff, ndc upwards;
    the gate poly sticks out on both sides."""
    return {"ndc": [(x, y, x + 4, y + 4), (x, y + 14, x + 4, y + 18)], "ndiff": [(x, y + 4, x + 4, y + 8),
            (x, y + 10, x + 4, y + 14)], "nfet": [(x, y + 8, x + 4, y + 10)],
            "poly": [(x - 4, y + 8, x, y + 10), (x + 4, y + 8, x + 8, y + 10)]}


def merge_layers(*parts: dict[str, list]) -> dict[str, list]:
    out: dict[str, list] = {}
    for part in parts:
        for layer, rects in part.items():
            out.setdefault(layer, []).extend(rects)
    return out


def strap06_mag() -> str:
    """REL-IR-06 on restest: the VPWR strap (three stacked metal1 tiles of widths 4, 6, 4) with a load at its
    top, and a metal2 island (no source) with two loads through via and metal1 to their ndc contacts."""
    strap = {"metal1": [(0, 0, 4, 20), (0, 20, 6, 40), (0, 40, 4, 60), (-10, 78, 14, 82)]}
    island = {"metal2": [(20, 0, 60, 4)], "via": [(24, 4, 28, 8), (50, 4, 54, 8)],
              "metal1": [(24, 8, 28, 12), (50, 8, 54, 12), (20, 30, 60, 34)]}
    layers = merge_layers(strap, load_column(0, 60), island, load_column(24, 12), load_column(50, 12))
    labels = ["rlabel metal1 0 0 4 2 0 VPWR", "port 1 nsew power bidirectional",
              "rlabel metal1 -10 78 -10 78 0 GND!", "rlabel metal1 20 30 20 30 0 GND!"]
    return mag_text("restest", layers, labels)


def strap18_mag() -> str:
    """REL-IR-18 on sky130A (magscale 1 2: 5 nm units): metal1 tiles (0,0)-(1,4) and (0,4)-(2,8) um, a via1
    above the second and metal2 above it with the VPWR port."""
    layers = {"metal1": [(0, 0, 200, 800), (0, 800, 400, 1600)], "metal2": [(50, 1700, 350, 2500)],
              "via1": [(50, 1600, 350, 1700)]}
    labels = ["rlabel metal2 50 2400 350 2500 0 VPWR", "port 1 nsew power bidirectional"]
    return mag_text("sky130A", layers, labels, magscale="1 2")


EXTRESIST = [p("extract all"), p("extresist simplify off"), p("extresist extout on"), p("extresist all")]


def network_cases() -> list[TclCase]:
    notes = ["Gate G1-NET (m10-reliability design D1, D15). The .res.ext with simplification off is the reference",
             "for the analysis network (NETWORK replay test, task 4.4); hefesto-cli's own extresist output must stay",
             "unchanged (Requirement \"Power-grid network extraction\")."]
    return [
        TclCase(id="REL-IR-06", capability=IR, requirements=["Power-grid network extraction", "Grid solver"],
                description="min tech (restest): a VPWR metal1 strap of 3 stacked tiles with a load at its top and "
                            "an isolated metal2 island with 2 loads; extract all, then extresist with simplify off "
                            "and extout on: 3 strap resistors in the .res.ext; the island is REL-IR-003's",
                body=lines("tech load input/restest -noprompt", "drc off", "load strap", *EXTRESIST),
                files={"restest.tech": rescmd_cases.TECH, "strap.mag": strap06_mag()}, driver=DRIVER, golden_area=AREA,
                collect=M7_COLLECT, notes=notes),
        TclCase(id="REL-IR-18", capability=IR, requirements=["Power-grid network extraction"],
                description="sky130A: a VPWR strap of two stacked metal1 tiles with a via1 to metal2; extract all, "
                            "then extresist with simplify off and extout on: resistor count, values, widths and "
                            "cut counts in the .res.ext",
                body=lines("drc off", "load strap18", *EXTRESIST), files={"strap18.mag": strap18_mag()},
                pdk="sky130A", driver=DRIVER, golden_area=AREA, collect=M7_COLLECT, notes=notes),
    ]


def network_files(case: TclCase) -> dict[str, str]:
    toml = tclcase.case_toml(case).replace("requires_commands = []",
                                           f"requires_commands = []\nreplayed_by = {_toml_str(NETWORK_REPLAY)}")
    files = {"case.toml": toml, "input/commands.tcl": tclcase.script(case)}
    files.update({f"input/{name}": text for name, text in case.files.items()})
    return files


# ---- hand-oracle cases (rule files, limits) -------------------------------------------------------------

@dataclass
class HandCase:
    id: str
    capability: str
    requirements: list[str]
    description: str
    expected: list[str]
    replayed_by: str
    files: dict[str, str] = field(default_factory=dict)


SOURCE = {"document": "Hefesto golden input (tests/golden/RELIABILITY)"}


def rule(rule_id: str, types: list[str], value: float, kind: str = "wire", ltype: str = "perWidth",
         **extra) -> dict:
    return {"id": rule_id, "types": types, "kind": kind, "metric": "avg", "direction": "any",
            "limit": {"type": ltype, "values": [{"tC": 105, "value": value}]}, **extra}


def rule_file(rules: list[dict], status: str = "user", pdk: str = "sg13g2") -> dict:
    return {"schema": 1, "pdk": pdk, "status": status, "source": SOURCE, "rules": rules}


def as_json(data: dict) -> str:
    return json.dumps(data, indent=2) + "\n"


def invalid_rule_files() -> dict[str, str]:
    """REL-EMR-04: one file per rejection code (each otherwise valid on sg13g2)."""
    m2 = rule("JMAXM2", ["metal2"], 2.0)
    zero = rule("JMAXM2", ["metal2"], 0.0)
    order = {**m2, "limit": {"type": "perWidth", "values": [{"tC": 125, "value": 1.0}, {"tC": 105, "value": 2.0}]}}
    files = {
        "malformed.json": '{"schema": 1, "pdk": "sg13g2", "status": "user", "rules": [\n',
        "value-zero.json": as_json(rule_file([zero])),
        "tc-order.json": as_json(rule_file([order])),
        "perarea-no-thickness.json": as_json(rule_file([rule("JMAXM2A", ["metal2"], 1.0, ltype="perArea")])),
        "overlap.json": as_json(rule_file([
            rule("IMAXM1", ["metal1"], 0.36, ltype="absolute", width={"min": 0.16, "max": 0.36, "maxInclusive": True}),
            rule("JMAXM1", ["metal1"], 1.0, width={"min": 0.30})])),
        "unavailable-with-rules.json": as_json(rule_file([m2], status="unavailable")),
        "via-and-contact.json": as_json(rule_file([rule("JMAXVIA1", ["via1"], 0.4, kind="via", ltype="perCut"),
                                                   rule("JMAXCONT", ["via1"], 0.2, kind="contact", ltype="perCut")])),
    }
    return {f"rules/{name}": text for name, text in files.items()}


LIMITS = {"current_table": {"rows": 1000001, "header": "device,current_A", "row": "X{k},1.000000e-06",
                            "k": "1-based row number", "limit": "1 000 000 rows (64 MiB)"},
          "rule_file": {"base": "input/rules/base.json", "pad": "the first rule's note grown with 'x' to 1048577 bytes",
                        "bytes": 1048577, "limit": "1 MiB, 4 096 rules"}}


def hand_cases() -> list[HandCase]:
    base = as_json(rule_file([rule("JMAXM2", ["metal2"], 2.0, note="")]))
    return [
        HandCase("REL-EMR-04", EMR, ["Rule file validation"],
                 "Invalid rule files on sg13g2: malformed JSON, value 0, non-ascending tC, perArea without thickness, "
                 "overlapping widths, unavailable with rules, a type in both via and contact",
                 ["rules/malformed.json: REL-EMR-001", "rules/value-zero.json: REL-EMR-003",
                  "rules/tc-order.json: REL-EMR-004", "rules/perarea-no-thickness.json: REL-EMR-005",
                  "rules/overlap.json: REL-EMR-006 naming IMAXM1 and JMAXM1",
                  "rules/unavailable-with-rules.json: REL-EMR-007", "rules/via-and-contact.json: REL-EMR-009",
                  "each file is rejected with an error and no rule of it is used"],
                 RULES_REPLAY, invalid_rule_files()),
        HandCase("REL-EMR-05", EMR, ["Rule file validation"], "A rule naming metal9 on sg13g2",
                 ["REL-EMR-008 names metal9 (warning)", "the rule JMAXM1 still applies to metal1"], RULES_REPLAY,
                 {"rules/metal9.json": as_json(rule_file([rule("JMAXM1", ["metal1", "metal9"], 1.0)]))}),
        HandCase("REL-EMR-08", EMR, ["EM rule file in the PDK store", "Rule source precedence"],
                 "Project override of JMAXM2 = 1.5 mA/um on sg13g2 (project/reliability/em-rules.json)",
                 ["the project file is the effective rule file", "metal2 w = 1.0 um gives I_lim = 1.5 mA",
                  "run.json names project/reliability/em-rules.json as the rule source"], RULES_REPLAY,
                 {"project/reliability/em-rules.json": as_json(rule_file([rule("JMAXM2", ["metal2"], 1.5)]))}),
        HandCase("REL-IR-20", IR, ["Reliability input limits"],
                 "A current table with 1 000 001 rows and a rule file over 1 MiB (expanded from input/limits.json)",
                 ["the table: a limit diagnostic naming the input, the limit and its value; no current applied",
                  "the rule file: a limit diagnostic naming the input, the limit and its value; no rule applied",
                  "nothing past either limit is read"], LIMITS_REPLAY,
                 {"limits.json": as_json(LIMITS), "rules/base.json": base}),
    ]


def hand_toml(case: HandCase) -> str:
    lines_ = [HEADER, "#", f"# {case.id} ({AREA}/CASES.md). Hand oracle: README.md and input/oracle.json.",
              f"# Generated by tools/golden/authoring/{DRIVER}.", "",
              "schema = 1", f"id = {_toml_str(case.id)}", f"area = {_toml_str(AREA)}",
              f"capability = {_toml_str(case.capability)}", f"requirements = {_toml_list(case.requirements)}",
              'tool = "magic"', f"description = {_toml_str(case.description)}",
              'capture_blocked = "hand oracle from the spec text (design D15); no reference tool (native capability)"',
              "", "[reference]", "", "[hefesto]", f"replayed_by = {_toml_str(case.replayed_by)}"]
    return "\n".join(lines_) + "\n" + _output_block("oracle.json", "oracle.json", "bytes", [])


def hand_readme(case: HandCase) -> str:
    out = [f"# {case.id}", "", case.description, "", "Reference: hand oracle from the spec text (design D15).", "",
           "Inputs: " + ", ".join(f"`input/{n}`" for n in sorted(case.files)) + ".", "",
           "Expected (the oracle):", "", *[f"- {e}" for e in case.expected], "", f"Checked by: {case.replayed_by}.",
           "", f"Generated by tools/golden/authoring/{DRIVER}; edit the generator, not this file.", ""]
    return "\n".join(out)


def hand_files(case: HandCase) -> dict[str, str]:
    oracle = {"case": case.id, "reference": "hand oracle from the spec text (design D15)",
              "inputs": sorted(case.files), "expected": case.expected, "replayed_by": case.replayed_by,
              "requirements": case.requirements}
    files = {"case.toml": hand_toml(case), "README.md": hand_readme(case), "input/oracle.json": as_json(oracle)}
    files.update({f"input/{name}": text for name, text in case.files.items()})
    return files


# ---- all cases, writing, checking -----------------------------------------------------------------------

def gate_of() -> dict[str, str]:
    """The capture gate of each captured case (design D1)."""
    out = {c.id: "G1-NET" for c in network_cases()}
    out.update({c.id: c.gate for c in [*solver_cases(), *chain_cases()]})
    return out


def all_files() -> dict[str, dict[str, str]]:
    out = {c.id: spice_files(c) for c in [*solver_cases(), *chain_cases()]}
    out.update({c.id: network_files(c) for c in network_cases()})
    out.update({c.id: hand_files(c) for c in hand_cases()})
    return dict(sorted(out.items()))


def write_all(cases_dir: Path = CASES) -> list[Path]:
    """Write every case under ``cases_dir``; expected/ is never touched, stale input/ files are removed."""
    written = []
    for case_id, files in all_files().items():
        for rel, text in files.items():
            target = cases_dir / case_id / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(text, encoding="utf-8", newline="")
            written.append(target)
        inputs = cases_dir / case_id / "input"
        for path in sorted(q for q in inputs.rglob("*") if q.is_file()):
            if str(path.relative_to(cases_dir / case_id)) not in files:
                path.unlink()
    return written


def _generated(path: Path, root: Path) -> bool:
    return "expected" not in path.relative_to(root).parts


def _changed(fresh: Path, cases_dir: Path) -> list[str]:
    """The freshly written files that are missing from ``cases_dir`` or differ there."""
    out = []
    for path in sorted(q for q in fresh.rglob("*") if q.is_file()):
        rel = path.relative_to(fresh)
        other = cases_dir / rel
        if not other.is_file() or not filecmp.cmp(path, other, shallow=False):
            out.append(f"tests/golden/{AREA}/cases/{rel}: differs from a fresh write")
    return out


def _foreign(fresh: Path, cases_dir: Path) -> list[str]:
    """The files of ``cases_dir`` (expected/ aside) that a fresh write does not produce."""
    if not cases_dir.is_dir():
        return []
    paths = sorted(q for q in cases_dir.rglob("*") if q.is_file() and _generated(q, cases_dir))
    return [f"tests/golden/{AREA}/cases/{q.relative_to(cases_dir)}: not written by {DRIVER}"
            for q in paths if not (fresh / q.relative_to(cases_dir)).is_file()]


def check(cases_dir: Path = CASES) -> list[str]:
    """Differences between the committed cases and a fresh write."""
    with tempfile.TemporaryDirectory() as tmp:
        fresh = Path(tmp)
        write_all(fresh)
        return _changed(fresh, cases_dir) + _foreign(fresh, cases_dir)


# ---- CI capture (golden-capture.yml, the RELIABILITY steps) ---------------------------------------------

def to_capture(case_dir: Path) -> bool:
    manifest = case_dir / "case.toml"
    if (case_dir / "expected" / "provenance.json").is_file() or not manifest.is_file():
        return False
    return not tomllib.loads(manifest.read_text(encoding="utf-8")).get("capture_blocked")


def gate_cases(gate: str) -> list[str]:
    return [case_id for case_id, g in sorted(gate_of().items()) if g == gate]


def dispatch_command() -> str:
    dirs = " ".join(f"tests/golden/{AREA}/cases/{c}" for c in sorted(gate_of()) if to_capture(CASES / c))
    return f'gh workflow run golden-capture.yml --ref <branch> -f mode=capture -f cases="{dirs}"'


def ci_capture(cases_file: Path, gate: str, image: str) -> int:
    """One RELIABILITY step: capture.py on the selected cases of ``gate`` without expected/, their expected/ copied
    into golden-expected/ and the sha256 of every captured file (provenance.json aside) written to the step
    summary, so the runs of the gate can be compared."""
    wanted = {f"tests/golden/{AREA}/cases/{c}" for c in gate_cases(gate)}
    selected = [line.strip().rstrip("/") for line in cases_file.read_text(encoding="utf-8").splitlines()]
    selected = [c for c in selected if c in wanted and to_capture(REPO / c)]
    if not selected:
        print(f"no {gate} case without expected/ selected")
        return 0
    epoch = subprocess.run(["git", "log", "-1", "--format=%ct"], cwd=REPO, capture_output=True, text=True).stdout
    env = {**os.environ, "SOURCE_DATE_EPOCH": epoch.strip()}
    proc = subprocess.run([sys.executable, str(REPO / "tools/golden/capture.py"), "--runner", "container",
                           "--image", image, "--only-missing", *selected], cwd=REPO, env=env, check=False)
    digests = collect_expected(selected)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as out:
            out.write(f"### RELIABILITY {gate} captures (sha256)\n\n```\n" + "\n".join(digests) + "\n```\n")
    print("\n".join(digests))
    return proc.returncode


def collect_expected(selected: list[str]) -> list[str]:
    out, digests = REPO / "golden-expected", []
    for case_dir in selected:
        expected = REPO / case_dir / "expected"
        if not expected.is_dir():
            continue
        shutil.copytree(expected, out / case_dir / "expected", dirs_exist_ok=True)
        for path in sorted(q for q in expected.rglob("*") if q.is_file() and q.name != "provenance.json"):
            digests.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(REPO)}")
    return digests


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--check", action="store_true", help="fail when the committed files differ from a fresh write")
    action.add_argument("--list", action="store_true", help="print the case ids with their capture gate")
    action.add_argument("--dispatch", action="store_true", help="print the golden-capture.yml dispatch command")
    action.add_argument("--out", type=Path, metavar="DIR", help="write the cases under DIR/<id>/ instead")
    action.add_argument("--ci-capture", type=Path, metavar="CASES_TXT", help="golden-capture.yml: capture one gate")
    parser.add_argument("--gate", choices=GATES, default="G1-NET", help="with --ci-capture: the gate's cases")
    parser.add_argument("--image", default="hefesto-golden:ci")
    args = parser.parse_args(argv)
    if args.check:
        problems = check()
        print("\n".join(problems) or f"{len(all_files())} {AREA} cases: no difference")
        return 1 if problems else 0
    if args.list:
        gates = gate_of()
        print("\n".join(f"{c} {gates.get(c, 'hand oracle')}" for c in all_files()))
        return 0
    if args.dispatch:
        print(dispatch_command())
        return 0
    if args.ci_capture:
        return ci_capture(args.ci_capture, args.gate, args.image)
    for path in write_all(args.out or CASES):
        print(path)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

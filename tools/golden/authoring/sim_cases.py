#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Writes the SIM golden cases of ``tests/golden/SIM/CASES.md`` (m9-lvs-simulation task 3.6, design D19).

Every input is Hefesto-authored from the ``simulation-*`` specs, or a file of the pinned PDK ngspice data
sets (``sky130-ngspice``, ``gf180mcu-ngspice``, ``ihp-ngspice``, staged as ``[[external]]`` inputs under
``input/pdk/``). Each ``case.toml`` names its ``provenance``. The DUT netlists of the layout cases come
from Magic in the capture image (``ext2spice`` with the forced settings of ``simulation-netlist-preparation``
"Layout DUT netlist generation"), on the inverter of ``rescmd_cases.py`` (technology ``restest``).

Each case is ``tests/golden/SIM/cases/<ID>/`` with ``case.toml`` and ``input/``:

* ``input/run.sh`` is the capture driver (tool ``ngspice``, ``argv = ["sh", "/work/input/run.sh"]``). It
  runs the reference ngspice of the image (47-hefesto2: the engine's pin and patch series, Q-SIM-23 (a)) in
  batch mode, one fresh process per deck, in a run folder whose ``.spiceinit`` holds the engine's fixed
  commands, the PDK initialisation commands and ``setseed 1`` (``simulation-engine-embedding``
  "Deterministic engine initialisation"), with ``HOME`` set to that folder. Every console goes to
  ``runs/<label>.log`` and is printed on stdout (not compared); ngspice runs under ``stdbuf -oL`` and the
  ``.spiceinit`` sets ``norefvalue``, so the log keeps ngspice's line order and holds no timed progress text;
* ``input/ref/<deck>.cir`` are the reference decks: the Hefesto deck ``input/<deck>.cir`` plus a
  ``.control`` block that runs it, writes every plot to ``/work/out/<raw>`` and echoes the values the case
  compares (``CSV <name>,<value>``);
* the compared outputs are files under ``out/``: raw files (``raw-tolerance``, Q-SIM-10, Q-SIM-17),
  ``values.csv`` (``meas-table`` with the case's declared tolerance; text cells compare exactly),
  ``messages.txt`` (ngspice error lines, bytes), ``exit.csv`` (the exit status of each run, bytes) and the
  Magic DUT netlists (bytes);
* ``input/hefesto.tcl`` is the Hefesto side: the same scenario through the ``sim`` command (capability
  ``simulation-command``), writing the same files under ``out/``.

The block between the ``SIM deferrals`` markers of ``tests/golden/deviations.toml``, rewritten by this
driver, lists every case: none replays yet (``deferred = "M9"`` with the reason of the case), and the iPadOS
cases and legs of design D19 are deferred to M14 (``M14_CASES``, ``M14_LEGS``: an iPadOS leg is an output
named ``ipados-<name>``, a copy of the desktop reference that only the iPadOS engine can replay).

    python3 tools/golden/authoring/sim_cases.py            # write the cases (never expected/)
    python3 tools/golden/authoring/sim_cases.py --check    # list stale files, write nothing
    python3 tools/golden/authoring/sim_cases.py --list     # case ids
    python3 tools/golden/authoring/sim_cases.py --deferred # the cases and legs deferred to M14
    python3 tools/golden/authoring/sim_cases.py --dispatch # the golden-capture.yml command
"""
from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import rescmd_cases  # noqa: E402  (the restest technology and the inverter of the NL-RES cases)

REPO = Path(__file__).resolve().parents[3]
CASES = REPO / "tests" / "golden" / "SIM" / "cases"
DEVIATIONS = REPO / "tests" / "golden" / "deviations.toml"
HEADER = "# SPDX-License-Identifier: Apache-2.0\n# Copyright 2026 The Hefesto Authors\n"
DECK_HEADER = "* SPDX-License-Identifier: Apache-2.0\n* Copyright 2026 The Hefesto Authors\n"
DRIVER = "tools/golden/authoring/sim_cases.py"

ENG = "simulation-engine-embedding"
NET = "simulation-netlist-preparation"
RES = "simulation-analyses-and-results"
UI = "simulation-ui-and-crossprobe"
CMD = "simulation-command"

# Declared tolerances (task 3.6): raw files use raw-tolerance (the Q-SIM-10 tolerances of
# simulation-engine-embedding "Cross-platform result consistency"); values.csv the same relative tolerance.
VALUES_CMP = "meas-table:value=1e-3/1e-12"
RAW_CMP = "raw-tolerance"

# --- PDK model sets and initialisation (simulation-netlist-preparation descriptor table) ---------------

def _set_paths(data_set: str, *paths: str) -> list[dict]:
    return [{"source": "pdk", "set": data_set, "path": p, "to": f"pdk/{p}"} for p in paths]


# The subsets of the ngspice data sets (scripts/fetch_pdk.py), staged under input/pdk/ at their own paths.
PDK_EXTERNAL = {
    "sky130": _set_paths("sky130-ngspice", "sky130A/libs.tech/combined", "sky130A/libs.ref/sky130_fd_pr/spice"),
    "gf180": _set_paths("gf180mcu-ngspice", "gf180mcuD/libs.tech/ngspice"),
    "ihp": _set_paths("ihp-ngspice", "ihp-sg13g2/libs.tech/ngspice", "ihp-sg13g2/libs.tech/verilog-a"),
}
PDK_PROVENANCE = {
    "sky130": "pdk:sky130-ngspice:sky130A/libs.tech/combined/sky130.lib.spice",
    "gf180": "pdk:gf180mcu-ngspice:gf180mcuD/libs.tech/ngspice/sm141064.ngspice",
    "ihp": "pdk:ihp-ngspice:ihp-sg13g2/libs.tech/ngspice/models/cornerMOSlv.lib",
}
PDK_INIT = {"": [], "sky130": ["set ngbehavior=hsa"], "gf180": ["set ngbehavior=hs"],
            "ihp": ["set ngbehavior=hsa", *(f"osdi /work/osdi/{m}.osdi" for m in
                                            ("psp103", "psp103_nqs", "r3_cmc", "mosvar", "cap_cmomi", "cap_cmomf"))]}
IHP_VA = {"psp103": "psp103/psp103.va", "psp103_nqs": "psp103/psp103_nqs.va", "r3_cmc": "r3_cmc/r3_cmc.va",
          "mosvar": "mosvar/mosvar.va", "cap_cmomi": "cap_cmomi/cap_cmomi.va", "cap_cmomf": "cap_cmomf/cap_cmomf.va"}
SKY130_LIB = '.lib "/work/input/pdk/sky130A/libs.tech/combined/sky130.lib.spice" {corner}'
GF180_LIB = ('.include "/work/input/pdk/gf180mcuD/libs.tech/ngspice/design.ngspice"\n'
             '.lib "/work/input/pdk/gf180mcuD/libs.tech/ngspice/sm141064.ngspice" {corner}')
IHP_LIB = '.lib "/work/input/pdk/ihp-sg13g2/libs.tech/ngspice/models/cornerMOSlv.lib" {corner}'


@dataclass
class Deck:
    """A Hefesto deck ``input/<name>.cir`` and its reference ``input/ref/<name>.cir``."""
    name: str
    body: str                                    # circuit and analysis cards (no title, no .end)
    plots: list[str] = field(default_factory=list)   # plots written to out/<raw>, in this order
    raw: str = ""                                # raw file name (default <name>.raw; "-" writes none)
    echoes: list[tuple[str, str]] = field(default_factory=list)  # (name, ngspice expression); ("@", plot)
    control: list[str] = field(default_factory=list)  # replaces "run" (commands before the writes)
    ascii: bool = False
    extra: list[str] = field(default_factory=list)    # control lines after the writes and echoes
    title: str = ""                                   # M9 R15: the composed deck's title (default deck_title)


@dataclass
class Case:
    id: str
    capability: str
    requirements: list[str]
    description: str
    decks: list[Deck] = field(default_factory=list)
    run: list[str] = field(default_factory=list)       # run.sh body
    outputs: list[tuple[str, str, str, list[str]]] = field(default_factory=list)
    hefesto: list[str] = field(default_factory=list)   # input/hefesto.tcl body
    files: dict[str, str] = field(default_factory=dict)
    pdks: list[str] = field(default_factory=list)
    reason: str = ""                                   # why the case does not replay yet (deferred to M9)
    magic: bool = False                                # the case runs Magic for a DUT netlist
    timeout_s: int = 900


# --- reference control blocks ---------------------------------------------------------------------------

def control(deck: Deck) -> list[str]:
    lines = [".control", "set numdgt=12", *(deck.control or ["run"])]
    if deck.ascii:
        lines.append("set filetype=ascii")
    raw = deck.raw or f"{deck.name}.raw"
    for index, plot in enumerate(deck.plots if raw != "-" else []):
        if index == 1:
            lines.append("set appendwrite")
        lines += [f"setplot {plot}", f"write /work/out/{raw}"]
    for name, expr in deck.echoes:
        if name == "@":
            lines.append(f"setplot {expr}")
            continue
        lines += [f"let hv_{name} = {expr}", f'echo "CSV {name},$&hv_{name}"']
    return lines + deck.extra + [".endc"]


# The PDK model lines of a reference deck (SKY130_LIB, GF180_LIB, IHP_LIB): the Hefesto deck leaves them out and its
# testbench gets them from the PDK descriptor (sim pdk, sim corner; simulation-netlist-preparation "Model library
# resolution"), so both decks name the same files.
PDK_LINE = re.compile(r'^\.(lib|include) "/work/input/pdk/')
PDK_CORNER = re.compile(r'^\.lib "/work/input/pdk/[^"]+" (\S+)$', re.M)


def deck_corner(deck: Deck) -> str:
    """The Hefesto corner of a reference deck's PDK section word (``mos_tt`` -> ``tt``), or ""."""
    m = PDK_CORNER.search(deck.body)
    return m[1].removeprefix("mos_") if m else ""


def deck_title(case_id: str, deck: Deck) -> str:
    """The title line of both decks: the raw files' ``Title:`` is the deck's title (R11-SIM-1)."""
    if deck.title:
        return deck.title
    return f"* {case_id} reference deck {deck.name}: input/{deck.name}.cir plus its control block"


def hefesto_deck(case_id: str, deck: Deck) -> str:
    """The Hefesto deck: the reference deck's lines without its control block (so ngspice's messages name the same
    line numbers) and without its PDK model lines; its input files are named relative to the project folder (the
    replay runs in a scratch folder, not /work)."""
    body = "\n".join(line for line in deck.body.rstrip().split("\n") if not PDK_LINE.match(line))
    body = body.replace("/work/input/", "input/")
    return f"{deck_title(case_id, deck)}\n{DECK_HEADER}{body}\n.end\n"


def reference_deck(case_id: str, deck: Deck) -> str:
    return (f"{deck_title(case_id, deck)}\n{DECK_HEADER}"
            f"{deck.body.rstrip()}\n" + "\n".join(control(deck)) + "\n.end\n")


# --- run.sh ---------------------------------------------------------------------------------------------

PROLOGUE = """#!/bin/sh
# {id} capture driver, generated by {driver} (m9-lvs-simulation design D19).
# Reference ngspice in batch mode, one fresh process per deck, each in its own run folder whose .spiceinit
# holds the engine's fixed commands, the PDK init commands and setseed 1; HOME is that folder.
mkdir -p out runs
echo "name,value" > out/values.csv
: > out/messages.txt
: > out/exit.csv
# init <dir> [<init line>...]: a run folder and its .spiceinit
init() {{
  d=$1; shift
  mkdir -p "$d"
  {{ echo "* reference run init ({driver})"; echo "set noaskquit"; echo "set nomoremode"; echo "set norefvalue"
     echo "set filetype=binary"; for l in "$@"; do echo "$l"; done; echo "setseed 1"; }} > "$d/.spiceinit"
}}
# ng <label> <deck> [<init line>...]: reference ngspice -b on /work/input/ref/<deck>.cir in runs/<label>. The
# log holds stdout and stderr: stdout is line-buffered (stdbuf -oL) so the lines keep ngspice's order, and
# norefvalue (init) drops the timed 'Reference value' progress text that would prefix the next message line.
ng() {{
  label=$1; deck=$2; shift 2
  init "/work/runs/$label" "$@"
  (cd "/work/runs/$label" && HOME="/work/runs/$label" stdbuf -oL ngspice -b "/work/input/ref/$deck.cir") \\
    > "/work/runs/$label.log" 2>&1
  rc=$?
  echo "== $label: exit $rc"; cat "/work/runs/$label.log"
  echo "$label,$rc" >> out/exit.csv
  grep '^CSV ' "/work/runs/$label.log" | sed 's/^CSV //' >> out/values.csv
  grep -E '^ *(Error|ERROR|error|Warning|warning)|[Tt]imestep too small|[Cc]ould not find|[Uu]nknown' \\
    "/work/runs/$label.log" | sed 's|/work/|<work>/|g' | sed "s|^|$label: |" >> out/messages.txt
}}
"""

MAGIC_HELPERS = """# magic <script>: headless Magic in /work/dut (the case's .mag files and restest.tech)
magic_run() {
  mkdir -p /work/dut && cp /work/input/*.mag /work/dut/
  (cd /work/dut && magic -dnull -noconsole "$1") > /work/runs/magic.log 2>&1
  rc=$?
  echo "== magic: exit $rc"; cat /work/runs/magic.log
  # Magic's console, the files it wrote and the node lines of its .ext files (out/magic.txt)
  { echo "== magic: exit $rc"; sed 's|/work/|<work>/|g' /work/runs/magic.log; echo "== files"
    (cd /work/dut && ls); for f in /work/dut/*.ext; do echo "== $(basename "$f")"; grep -E '^(node|cap|resist|port) ' "$f"; done
  } > out/magic.txt
}
# dutinc <spice> <out>: the DUT text without its top-level .end (simulation-netlist-preparation)
dutinc() { grep -v -i '^\\.end *$' "$1" > "$2"; }
# xdut <inc> <cell> <pin=node>...: the Xdut card, ports bound by name, unbound ports keep their names
xdut() {
  inc=$1; cell=$2; shift 2
  awk -v cell="$cell" -v binds="$*" 'BEGIN { n = split(binds, b, " ")
      for (i = 1; i <= n; i++) { split(b[i], kv, "="); m[kv[1]] = kv[2] } }
    tolower($1) == ".subckt" && tolower($2) == tolower(cell) {
      line = "Xdut"; for (i = 3; i <= NF; i++) { p = $i; line = line " " ((p in m) ? m[p] : p) }
      print line " " $2; exit }' "$inc"
}
# tb <template> <xdut card> <deck>: the reference testbench with its Xdut card
tb() { sed "s|@XDUT@|$2|" "/work/input/ref/$1.cir" > "/work/input/ref/$3.cir"; }
# tbdut <template> <dut text> <deck>: the deck Hefesto composes (M9 R15) with Magic's DUT text in place of @DUT@
tbdut() {
  awk -v f="$2" '$0 == "@DUT@" { while ((getline l < f) > 0) print l; next } { print }' \\
    "/work/input/ref/$1.cir" > "/work/input/ref/$3.cir"
}
"""

OSDI_HELPER = """# The IHP OSDI modules, compiled from the ihp-ngspice set's Verilog-A sources (Q-SIM-23 (a)).
mkdir -p /work/osdi
for m in {modules}; do
  openvaf-r -D__NGSPICE__ -o "/work/osdi/$m.osdi" "/work/input/pdk/ihp-sg13g2/libs.tech/verilog-a/$(osdi_src $m)" \\
    > "/work/runs/openvaf-$m.log" 2>&1 || echo "openvaf $m failed" >> out/messages.txt
done
"""


def osdi_lines() -> str:
    cases = " ".join(f"{m}) echo {src} ;;" for m, src in IHP_VA.items())
    return (f"osdi_src() {{ case $1 in {cases} esac; }}\n"
            + OSDI_HELPER.format(modules=" ".join(IHP_VA)))


def run_script(case: Case) -> str:
    text = PROLOGUE.format(id=case.id, driver=DRIVER)
    if case.magic:
        text += MAGIC_HELPERS
    if "ihp" in case.pdks:
        text += osdi_lines()
    return text + "\n".join(case.run) + "\nexit 0\n"


def ng(label: str, deck: str, pdk: str = "") -> str:
    """The run.sh line of one reference run with the init commands of ``pdk``."""
    args = " ".join(f"'{line}'" for line in PDK_INIT[pdk])
    return f"ng {label} {deck}" + (f" {args}" if args else "")


# --- outputs --------------------------------------------------------------------------------------------

def raw_out(name: str) -> tuple[str, str, str, list[str]]:
    return (name, f"out/{name}", RAW_CMP, [])


def values_out(name: str = "values.csv", comparator: str = VALUES_CMP) -> tuple[str, str, str, list[str]]:
    return (name, f"out/{name}", comparator, [])


def text_out(name: str) -> tuple[str, str, str, list[str]]:
    return (name, f"out/{name}", "bytes", [])


# Masks of time-dependent lines (verify run 46806285994): Magic's build stamp and the raw header's Date: line
# of a file compared byte for byte.
MAGIC_BUILD_MASK = r"regex:Compiled on [^\n]*"
DATE_MASK = r"regex:(?m)^Date: [^\n]*"
VALUES = values_out()
MESSAGES = text_out("messages.txt")
EXITS = text_out("exit.csv")


# --- shared circuits ------------------------------------------------------------------------------------

DIV = "V1 in 0 1.8\nR1 in out 1k\nR2 out 0 2k\n.op"
RC1_CIRCUIT = "V1 in 0 PULSE(0 1 0 1p 1p 1 2)\nR1 in out 1k\nC1 out 0 1p"
RC1 = RC1_CIRCUIT + "\n.tran 1p 10n"
# "RC1 with tstop 1 ms": a 1 us step keeps it at about 1000 points (with a 1 ps step the default TMAX is 1 ps).
RC1_LONG = RC1_CIRCUIT + "\n.tran 1u 1m"
# RC1 for the ASCII raw files: a 10 ps step (1000 points) keeps the committed file small.
RC1_ASCII = RC1_CIRCUIT + "\n.tran 10p 10n"
END = "length(time)-1"


def div_deck(name: str = "div") -> Deck:
    return Deck(name, DIV, ["op1"], echoes=[("v_out", "v(out)")])


def rc1_deck(name: str = "rc1", body: str = RC1) -> Deck:
    return Deck(name, body, ["tran1"], echoes=[("v_out_end", f"v(out)[{END}]"), ("t_end", f"time[{END}]")])


def sky130_inverter(corner: str = "tt", vdd: str = "1.8", temp: str = "") -> str:
    lines = [SKY130_LIB.format(corner=corner), f"Vdd vdd 0 {vdd}", "Vin in 0 pulse(0 {v} 1n 100p 100p 5n 10n)"
             .format(v=vdd), "X1 out in 0 0 sky130_fd_pr__nfet_01v8 w=0.65 l=0.15",
             "X2 out in vdd vdd sky130_fd_pr__pfet_01v8_hvt w=1 l=0.15", "C1 out 0 5f"]
    if temp:
        lines.append(f".temp {temp}")
    return "\n".join(lines + [".tran 10p 20n"])


def sky130_tran_deck(name: str, corner: str = "tt", vdd: str = "1.8", temp: str = "") -> Deck:
    return Deck(name, sky130_inverter(corner, vdd, temp), ["tran1"],
                echoes=[(f"v_out_end_{name}", f"v(out)[{END}]")])


def single(case_id: str, capability: str, requirements: list[str], description: str, decks: list[Deck],
           hefesto: list[str], reason: str, pdk: str = "", outputs: list | None = None) -> Case:
    """A case that runs each deck once with the init commands of ``pdk``."""
    run = [ng(d.name, d.name, pdk) for d in decks]
    outs = outputs if outputs is not None else (
        [raw_out(d.raw or f"{d.name}.raw") for d in decks if d.plots and d.raw != "-"] + [VALUES, EXITS])
    return Case(case_id, capability, requirements, description, decks, run, outs, hefesto,
                pdks=[pdk] if pdk else [], reason=reason)


def tcl_value(expr: str, job: str = "$job") -> str:
    """The Tcl of an echoed ngspice expression over the job's vectors (HV_PROLOGUE)."""
    if m := re.fullmatch(r"(.+)\[length\(time\)-1\]", expr):
        return f"[hv_last {job} {m[1]}]"
    if m := re.fullmatch(r"mag\((.+)\[(\d+)\]\)", expr):
        return f"[hv_at {job} {m[1]} {m[2]} mag]"
    if m := re.fullmatch(r"(.+)\[(\d+)\]", expr):
        return f"[hv_at {job} {m[1]} {m[2]} re]"
    if m := re.fullmatch(r"length\((.+)\)", expr):
        return f"[llength [hv_vec {job} {m[1]}]]"
    return f"[hv_at {job} {expr} 0 re]"


def hef_echoes(deck: Deck, job: str = "$job") -> list[str]:
    """The values.csv rows of ``deck``'s echoes ("@" entries select a plot: a job has one)."""
    return [f"hv_put {name} {tcl_value(expr, job)}" for name, expr in deck.echoes if name != "@"]


def hef_run(deck: Deck, label: str = "", run_options: str = "") -> list[str]:
    """One reference run on the Hefesto side: the deck as a raw DUT, its exit status, the raw file run.sh writes
    and its echoed values."""
    lines = [f"sim dut none input/{deck.name}.cir",
             f"set job [hv_run {label or deck.name}{' ' + run_options if run_options else ''}]"]
    raw = deck.raw or f"{deck.name}.raw"
    if deck.plots and raw != "-":
        # `set nopadding` in the reference's control block: ngspice writes the `unpadded` flag (M9 R13).
        unpadded = " -unpadded" if "set nopadding" in deck.control else ""
        fmt = "rawascii" if deck.ascii else "raw"
        lines.append(f"catch {{sim export $job out/{raw} -format {fmt}{unpadded}}}")
    return lines + hef_echoes(deck)


def hef_decks(tb: str, decks: list[Deck], setup: list[str] = ()) -> list[str]:
    """A testbench ``tb`` that runs each deck once, in order (single())."""
    return [f"sim testbench new {tb}", *setup, *(line for d in decks for line in hef_run(d))]


def hef_raw(tb: str, deck: str, exports: list[str] | None = None, extra: list[str] = ()) -> list[str]:
    """The Hefesto side of a raw-deck case: one job, its raw file and values exported."""
    lines = [f"sim testbench new {tb}", f"sim dut none input/{deck}.cir", *extra,
             "set job [lindex [sim run -wait] 0]"]
    for name in exports or [f"{deck}.raw"]:
        lines.append(f"sim export $job out/{name} -format raw")
    return lines


# Reasons a case does not replay yet (deviations.toml, deferred = "M9").
# M9 R10: hefesto-cli now finds hefesto-simd in the build tree (src/cli/worker_host_posix.cpp
# resolve_worker_program, task 14.1 round-4 open item (2)) and hefesto.tcl writes the raw files with
# 'sim export'; what is left is a replay leg whose build has the engine.
WRITERS = ("the golden legs of ci.yml build without HEFESTO_BUILD_NGSPICE, so 'sim run' has no engine there; "
           "replays on the engine-enabled leg (ci.yml engine-boundary-release, beta-exit open item of M9 R10), "
           "where hefesto.tcl's 'sim export' writes the raw files and its values.csv/exit.csv rows still need a "
           "check against a first engine replay")
WHOLE = "needs an engine-enabled replay leg: " + WRITERS
LAYOUT = ("the layout DUT path needs the 13.4/14.2 layout netlister fixes of round 7 (extresist w=, rnode names) and "
          "the replay driver of the compared files (task 14.1); " + WHOLE)
PDKSET = ("needs the PDK ngspice data sets on a ci.yml replay leg (only golden-capture.yml fetches them) and the "
          "replay driver; " + WHOLE)
SPECFIXED = ("the Hefesto-only part of the case (states, timelines, texts) has no reference-tool counterpart and is "
             "checked by the unit tests of its requirement; the reference vectors replay once there is a Hefesto-side "
             "writer of the compared files: " + WRITERS)


# --- SIM-ENG: simulation-engine-embedding --------------------------------------------------------------

MALFORMED = [
    "R1 a", "R1 a 0", "Q1 a b", "M1 d g s b nosuchmodel", "V1 a 0 PULSE(", "V1 a 0 SIN(0 1", "X1 a b nosub",
    ".subckt s a b\nR1 a b 1k", ".ends", ".model m nmos level=999", "R1 a 0 1k\nR1 a 0 2k", "C1 a 0 -",
    "L1 a 0 1q", "E1 a 0 b", "G1 a 0", "F1 a 0 Vx", "H1 a 0", "B1 a 0 V=", "B1 a 0 V=1/(", ".param p=",
    ".param p={1/0}\nR1 a 0 {p}", ".include /nonexistent/x.lib", ".lib /nonexistent/x.lib tt", ".tran",
    ".tran 1n", ".ac dec", ".dc V9 0 1 0.1", ".noise v(a)", ".tf", ".op extra junk", "V1 a 0 dc 1\n.tran -1 1n",
    "V1 a 0 dc 1\n.tran 1n -1", "V1 a 0 PWL(0 0 1n)", "V1 a 0 PWL(1n 0 0 1)", "\x01\x02\x03",
    "R1 a 0 1k " + "x" * 300, "*" * 4000, ".global", ".options reltol=", ".temp", ".ic v(a)=",
    ".nodeset v(a)=", ".save @@@", "K1 L1 L2 2", "T1 a 0 b 0", "S1 a 0 b 0 nosw", "W1 a 0 Vx nosw",
    "D1 a 0", "J1 a b c njf", ".end garbage",
]
assert len(MALFORMED) == 50


def eng07() -> Case:
    decks = [Deck(f"bad{i:02d}", body + "\n.op", raw="-") for i, body in enumerate(MALFORMED, 1)]
    decks.append(div_deck())
    run = [ng(d.name, d.name) for d in decks]
    hef = ["sim engine reset", *[line for d in decks[:-1] for line in (
        f"sim dut none input/{d.name}.cir", "catch {sim run -wait}", "sim dut none input/div.cir",
        "lappend jobs [lindex [sim run -wait] 0]")]]
    return Case("SIM-ENG-07", ENG, ["Cancellation and fault states"],
                "50 malformed decks run in sequence in one engine, each followed by DIV (Q-SIM-11): the reference "
                "exit status of each deck and the DIV vector after them.", decks, run,
                [raw_out("div.raw"), VALUES, EXITS], hef, reason="iPadOS only")


def eng_cases() -> list[Case]:
    out = []
    out.append(Case(
        "SIM-ENG-01", ENG, ["Cross-platform result consistency", "ngspice embedded as a library"],
        "DIV as a raw deck, sim run -wait: v(out) against reference ngspice. The iPadOS leg compares "
        "ipados-values.csv (M14).", [div_deck()],
        [ng("div", "div"), "cp out/values.csv out/ipados-values.csv"],
        [raw_out("div.raw"), VALUES, values_out("ipados-values.csv"), EXITS],
        hef_decks("eng01", [div_deck()]), reason=WHOLE))
    ps = "set ngbehavior=ps"
    out.append(Case(
        "SIM-ENG-02", ENG, ["Deterministic engine initialisation"],
        "A .spiceinit with 'set ngbehavior=ps' in HOME and in the working folder; sky130A inverter testbench. "
        "Reference: the run with the engine's init (hsa; inv.raw), which Hefesto must reproduce with the stray "
        "files present; the run that reads the stray file (ps mode: the sky130 .lib fails to load) is kept as its "
        "exit status and messages.",
        [Deck("inv", sky130_inverter(), ["tran1"], echoes=[("v_out_end", f"v(out)[{END}]")],
              extra=['echo "CSV ngbehavior,$ngbehavior"'])],
        [ng("inv", "inv", "sky130"), f"mkdir -p runs/ps && echo '{ps}' > runs/ps/.spiceinit",
         "sed 's|/work/out/inv.raw|/work/out/ps-inv.raw|' input/ref/inv.cir > input/ref/ps-inv.cir",
         "(cd runs/ps && HOME=/work/runs/ps stdbuf -oL ngspice -b /work/input/ref/ps-inv.cir) > runs/ps.log 2>&1; "
         "echo \"ps,$?\" >> out/exit.csv; cat runs/ps.log",
         "grep -E '^ *(Error|ERROR)' runs/ps.log | sed 's|/work/|<work>/|g; s|^|ps: |' >> out/messages.txt",
         "grep '^CSV ngbehavior' runs/ps.log | sed 's/^CSV ngbehavior/ps_ngbehavior/' >> out/values.csv"],
        [raw_out("inv.raw"), VALUES, MESSAGES, EXITS],
        ["file mkdir home", "set f [open home/.spiceinit w]; puts $f {set ngbehavior=ps}; close $f",
         "set f [open .spiceinit w]; puts $f {set ngbehavior=ps}; close $f", "set env(HOME) [file normalize home]",
         "sim testbench new eng02", "sim pdk sky130A", "sim dut none input/inv.cir", "set job [hv_run inv]",
         "sim export $job out/inv.raw -format raw", f"hv_put v_out_end {tcl_value(f'v(out)[{END}]')}",
         "if {[regexp {Compatibility modes selected: ([a-z ]+)} [read [open sim/$job/log.txt]] -> m]} "
         "{hv_put ngbehavior [string map {{ } {}} $m]}"],
        pdks=["sky130"], reason=PDKSET))
    noise = "V1 n 0 dc 0 trnoise(10m 1n 0 0)\nR1 n 0 1k\n.tran 1n 1u"
    out.append(Case(
        "SIM-ENG-03", ENG, ["Deterministic engine initialisation"],
        "trnoise deck run twice in fresh engines with setseed 1 (patch 0004): bitwise comparison of v(n) "
        "(ASCII raw files without their Date: line).",
        [Deck("noise", noise, ["tran1"], ascii=True)],
        [ng("noise-1", "noise"), "mv out/noise.raw out/noise-1.raw", ng("noise-2", "noise"),
         "mv out/noise.raw out/noise-2.raw",
         "grep -v '^Date:' out/noise-1.raw > runs/n1; grep -v '^Date:' out/noise-2.raw > runs/n2",
         "if cmp -s runs/n1 runs/n2; then echo 'bitwise,identical'; else echo 'bitwise,different'; fi "
         ">> out/values.csv", "rm -f out/noise-2.raw"],
        [raw_out("noise-1.raw"), VALUES, EXITS],
        ["sim testbench new eng03", "sim dut none input/noise.cir", "set a [hv_run noise-1]",
         "sim export $a out/noise-1.raw -format rawascii", "sim engine reset", "set b [hv_run noise-2]",
         "sim export $b out/noise-2.raw -format rawascii",
         "proc body {f} {set c [open $f]; set t [read $c]; close $c; regsub -all -line {^Date:.*$} $t {} t; return $t}",
         "hv_put bitwise [expr {[body out/noise-1.raw] eq [body out/noise-2.raw] ? {identical} : {different}}]",
         "file delete out/noise-2.raw"],
        reason=WHOLE))
    out.append(Case(
        "SIM-ENG-04", ENG, ["Single engine instance per address space"],
        "Re-authored for design D9: jobs A (RC1 with tstop 1 ms) and B (DIV) submitted back to back to a pool of "
        "one worker (sim engine workers 1): B stays queued until A is final. Reference: both jobs' vectors.",
        [rc1_deck("a", RC1_LONG), div_deck("b")], [ng("a", "a"), ng("b", "b")],
        [raw_out("b.raw"), VALUES, EXITS],
        ["sim engine workers 1", "sim testbench new eng04", "sim dut none input/a.cir", "set a [sim run]",
         "sim dut none input/b.cir", "set b [sim run]", "set f [open out/timeline.txt w]",
         "while {[lindex [sim status $a] 0] ni {completed failed cancelled}} {puts $f \"B [sim status $b]\"}",
         "close $f", "while {[lindex [sim status $b] 0] ni {completed failed cancelled}} {after 10}",
         "foreach {label job} [list a $a b $b] {hv_exit $label [expr {[lindex [sim status $job] 0] eq {completed} ? 0 : 1}]}",
         "sim export $b out/b.raw -format raw", *hef_echoes(rc1_deck("a", RC1_LONG), "$a"),
         *hef_echoes(div_deck("b"), "$b"), "catch {sim engine workers 4}"], reason=SPECFIXED))
    out.append(Case(
        "SIM-ENG-05", ENG, ["Cancellation and fault states"],
        "RC1 with tstop 1 ms cancelled at about 30 %: the uninterrupted reference run (rc1.raw, its end time); "
        "Hefesto's partial time vector must be a prefix of it and the job must reach cancelled within 2 s.",
        [rc1_deck("rc1", RC1_LONG)], [ng("rc1", "rc1")], [raw_out("rc1.raw"), VALUES, EXITS],
        ["sim testbench new eng05", "sim dut none input/rc1.cir", "set job [sim run]",
         "while {[lindex [sim status $job] 1] < 0.3 && [lindex [sim status $job] 0] ni {completed failed cancelled}} "
         "{after 1}", "catch {sim cancel $job}",
         "after 2000", "set f [open out/cancelled.txt w]; puts $f [sim status $job]; close $f",
         "# the compared files: the same deck run to its end", *hef_run(rc1_deck("rc1", RC1_LONG))],
        reason=SPECFIXED))
    out.append(Case(
        "SIM-ENG-06", ENG, ["Cancellation and fault states", "Callback contract"],
        "Re-authored for D-25: a deck that makes ngspice take its controlled-exit path (unbalanced .subckt, "
        "Hefesto validation bypassed by a test hook); the next DIV job runs in a replaced worker (another process "
        "id). Reference: the fatal deck's messages and exit status, then DIV in a new process.",
        [Deck("fatal", ".subckt s a b\nR1 a b 1k\nX1 1 0 s\nV1 1 0 1\n.op", raw="-"), div_deck()],
        [ng("fatal", "fatal"), ng("div", "div")], [raw_out("div.raw"), VALUES, MESSAGES, EXITS],
        hef_decks("eng06", [Deck("fatal", ".subckt s a b\nR1 a b 1k\nX1 1 0 s\nV1 1 0 1\n.op", raw="-"), div_deck()]),
        reason=SPECFIXED))
    out.append(eng07())
    out.append(Case(
        "SIM-ENG-08", ENG, ["Crash containment on desktop"],
        "macOS worker mode; a test hook sends SIGKILL to the worker during RC1: job state and diagnostic "
        "'simulation engine terminated', the unsaved layout edit kept; the reference is the next DIV run.",
        [div_deck()], [ng("div", "div")], [raw_out("div.raw"), VALUES, EXITS],
        hef_decks("eng08", [div_deck()]), reason=SPECFIXED))
    out.append(single("SIM-ENG-09", ENG, ["In-process execution on iPadOS"],
                      "iPad: modify cell inv, start a simulation: the autosave precedes the deck load (event log). "
                      "Reference: the RC1 vectors.", [rc1_deck()], hef_decks("eng09", [rc1_deck()]), "iPadOS only"))
    out.append(single("SIM-ENG-10", ENG, ["In-process execution on iPadOS"],
                      "iPad: background the app during RC1 (tstop 1 ms) and return after 30 s: pause/resume events; "
                      "the final vectors equal the uninterrupted reference run.", [rc1_deck("rc1", RC1_LONG)],
                      hef_decks("eng10", [rc1_deck("rc1", RC1_LONG)]), "iPadOS only"))
    corners = ["tt", "ff", "ss", "sf", "fs"]
    out.append(Case(
        "SIM-ENG-11", ENG, ["Multiple simulations and corner parallelism"],
        "Re-authored: 5-corner sky130A sweep with workers N=1 and N=4 and a result budget of 256 MiB, which lets "
        "the pool formula reach 4 workers on a host with 4 GiB of memory or more (min(4, physical_cores - 1) and "
        "at least 2 on smaller runners): bitwise vector equality between N=1 and N=4; reference vectors per corner.",
        [sky130_tran_deck(f"inv_{c}", c) for c in corners], [ng(f"inv_{c}", f"inv_{c}", "sky130") for c in corners],
        [*(raw_out(f"inv_{c}.raw") for c in corners), VALUES, EXITS],
        ["# result budget 256 MiB (testbench setting; the sim command has no budget option yet)",
         "sim testbench new eng11", "sim pdk sky130A", "sim dut none input/inv_tt.cir",
         "sim corner sweep tt,ff,ss,sf,fs -temp 27", "sim engine workers 1", "set one [sim run -all -wait]",
         "catch {sim engine workers 4}", "set four [sim run -all -wait]",
         "set f [open out/n1-n4.txt w]",
         "foreach a $one b $four {puts $f [expr {[sim vector $a tran1 v(out)] eq [sim vector $b tran1 v(out)]}]}",
         "close $f"],
        pdks=["sky130"], reason=PDKSET))
    out.append(Case(
        "SIM-ENG-12", ENG, ["No runtime loading of executable code on iPadOS"],
        "iPad deck with pre_osdi /x/mymodel.osdi: the error text, no file opened as code. Reference: what "
        "ngspice does with the same line (messages).",
        [Deck("osdi", "V1 a 0 1\nR1 a 0 1k\n.op", raw="-", control=["pre_osdi /x/mymodel.osdi", "run"],
              echoes=[("v_a", "v(a)")])],
        [ng("osdi", "osdi")], [VALUES, MESSAGES, EXITS],
        ["sim testbench new eng12", "sim dut none input/osdi.cir", "sim extra add {pre_osdi /x/mymodel.osdi}",
         "catch {sim run -wait} err", "puts $err"], reason="iPadOS only"))
    ihp_inv = (IHP_LIB.format(corner="mos_tt") + "\nVdd vdd 0 1.2\nVin in 0 pulse(0 1.2 1n 50p 50p 2n 4n)\n"
               "XM1 out in 0 0 sg13_lv_nmos w=1u l=0.13u ng=1\nXM2 out in vdd vdd sg13_lv_pmos w=2u l=0.13u ng=1\n"
               "C1 out 0 5f\n.tran 5p 10n")
    out.append(Case(
        "SIM-ENG-13", ENG, ["OSDI compact models"],
        "sg13g2 inverter transient with the OpenVAF-reloaded psp103 modules: v(out) against reference ngspice. "
        "Desktop leg inv.raw; the iPadOS leg ipados-inv.raw (M14, statically registered modules).",
        [Deck("inv", ihp_inv, ["tran1"], echoes=[("v_out_end", f"v(out)[{END}]")])],
        [ng("inv", "inv", "ihp"), "cp out/inv.raw out/ipados-inv.raw",
         "grep -h 'osdi' runs/inv.log | sed 's|/work/|<work>/|g' > out/osdi.txt"],
        [raw_out("inv.raw"), raw_out("ipados-inv.raw"), VALUES, EXITS],
        hef_decks("eng13", [Deck("inv", ihp_inv, ["tran1"], echoes=[("v_out_end", f"v(out)[{END}]")])],
                  ["sim pdk sg13g2"]),
        pdks=["ihp"], reason=PDKSET))
    version = ["ngspice -v > runs/version.log 2>&1; cat runs/version.log",
               "sed -n 's/.*ngspice-\\([0-9A-Za-z.+-]*\\).*/version,\\1/p' runs/version.log | head -1 >> out/values.csv"]
    out.append(Case("SIM-ENG-14", ENG, ["ngspice build configuration and license hygiene"],
                    "Release build licence manifest: the component and licence list. Reference: the version the "
                    "image's ngspice reports (the build the manifest describes).", [], version,
                    [values_out("values.csv", "bytes")],
                    ["puts [sim engine]", "hv_put version [dict get [sim engine] version]"], reason=SPECFIXED))
    out.append(Case("SIM-ENG-15", ENG, ["ngspice embedded as a library"],
                    "sim engine on each platform (simulation-command 'Engine subcommand'): the key-value list. "
                    "Reference: the ngspice version string.", [], version, [values_out("values.csv", "bytes")],
                    ["set f [open out/engine.txt w]; puts $f [sim engine]; close $f",
                     "hv_put version [dict get [sim engine] version]"], reason=SPECFIXED))
    return out


# --- layout DUTs (Magic, technology restest) -----------------------------------------------------------

def inv_mag(labels: dict[str, tuple[str, int, int]] | None = None, extra: list = (), more: list[str] = ()) -> str:
    """The NL-RES inverter (rescmd_cases.SHAPES: an inverter driving a 400x2 metal1 wire to two nfet gates)
    with port labels; ``labels`` maps a port name to (layer, x, y)."""
    labels = labels or {"in": ("metal1", 0, -8), "out": ("metal1", 300, 6), "GND!": ("metal1", -6, -2),
                        "VDD!": ("metal1", -6, 18)}
    out = ["magic", "tech restest", "timestamp 100"]
    by_layer: dict[str, list] = {}
    for layer, rect in [*rescmd_cases.SHAPES, *extra]:
        by_layer.setdefault(layer, []).append(rect)
    for layer, rects in by_layer.items():
        out.append(f"<< {layer} >>")
        out += [f"rect {x1} {y1} {x2} {y2}" for x1, y1, x2, y2 in rects]
    out.append("<< labels >>")
    for number, (name, (layer, x, y)) in enumerate(labels.items(), 1):
        out += [f"rlabel {layer} {x} {y} {x} {y} 0 {name}", f"port {number} nsew signal inout"]
    out += list(more)
    return "\n".join(out + ["<< end >>"]) + "\n"


# inv with an internal node `mid` (a load gate's floating diffusion), for the probe cases.
MID = ["rlabel ndiff 196 20 196 20 0 mid"]


def buf_mag() -> str:
    """Cell buf: inv_0 at the origin, inv_1 at x=500, inv_0's wire routed to inv_1's input."""
    rects = [(404, -12, 408, 8), (404, -12, 503, -8), (499, -12, 503, -4),
             (-1, -8, 3, -4), (798, 6, 802, 8), (-6, -2, -2, 4), (-6, 10, -2, 18)]
    out = ["magic", "tech restest", "timestamp 100", "<< metal1 >>", *(f"rect {a} {b} {c} {d}" for a, b, c, d in rects)]
    for use, dx in (("inv_0", 0), ("inv_1", 500)):
        out += [f"use inv  {use}", "timestamp 100", f"transform 1 0 {dx} 0 1 0", f"box {dx - 8} -12 {dx + 410} 24"]
    out.append("<< labels >>")
    for number, (name, x, y) in enumerate((("A", 0, -8), ("Y", 800, 6), ("GND!", -6, -2), ("VDD!", -6, 18)), 1):
        out += [f"rlabel metal1 {x} {y} {x} {y} 0 {name}", f"port {number} nsew signal inout"]
    return "\n".join(out + ["<< end >>"]) + "\n"


FORCED = ["format ngspice", "hierarchy on", "subcircuits top on", "subcircuits descend on", "scale off",
          "renumber off", "global on", "blackbox off", "merge none", "short resistor"]
MODE = {"none": ["cthresh infinite", "extresist off"], "c": ["cthresh 0", "extresist off"],
        "rc": ["cthresh 0", "extresist on"]}


def magic_script(cell: str, steps: list[tuple[str, str]], edit: list[str] = ()) -> str:
    """Magic Tcl: extract ``cell``, then for each (mode, file) netlist it with the forced settings of
    simulation-netlist-preparation into /work/out/<file>; ``edit`` runs after the first netlist."""
    lines = ["# Generated by " + DRIVER + ": the layout DUT netlist (Layout DUT netlist generation).",
             "tech load /work/input/restest -noprompt", "drc off", f"load {cell}", "select top cell",
             "catch {extract all} r; puts \"extract: $r\""]
    for index, (mode, target) in enumerate(steps):
        if index == 1 and edit:
            lines += [*edit, "catch {extract all} r; puts \"re-extract: $r\""]
        if mode == "rc":
            lines.append("catch {extresist} r; puts \"extresist: $r\"")
        lines += [f"catch {{ext2spice {s}}}" for s in FORCED + MODE[mode]]
        lines.append(f'puts "{mode}: cthresh [ext2spice cthresh] extresist [ext2spice extresist]"')
        lines += [f"catch {{ext2spice {cell}}} r; puts \"ext2spice {mode}: $r\"",
                  f"catch {{file rename -force {cell}.spice /work/out/{target}}} r"]
    return "\n".join(lines + ["quit -noprompt"]) + "\n"


MIN_MODELS = ".model nfet nmos level=1 vto=0.5 kp=200u\n.model pfet pmos level=1 vto=-0.5 kp=100u"
INV_BINDS = "in=in out=out GND=GND VDD=vdd"
BUF_BINDS = "A=in Y=out GND=GND VDD=vdd"


# M9 R14: the Hefesto side of a layout DUT case reads the min tech and the cell from input/ as Magic's dut.tcl
# does, and hv_dut writes the DUT text of a deck Hefesto composed: the lines between its title and the DUT
# instance `Xdut`, which are the layout netlister's text (simulation-netlist-preparation "Layout DUT netlist
# generation"), compared byte for byte with Magic's ext2spice output under the forced settings.
LAYOUT_SETUP = "addpath input\ntech load input/restest -noprompt\ndrc off\nload {cell}"
HV_DUT = """proc hv_dut {deck file} {
  set f [open $deck]; set lines [split [read $f] \\n]; close $f
  set end [lsearch -glob $lines {Xdut *}]
  set out [open $file w]; puts -nonewline $out [join [lrange $lines 1 [expr {$end - 1}]] \\n]\\n; close $out
}"""


def layout_tb(name: str, inc: str, analysis: str = ".tran 10p 10n", sources: str = "") -> str:
    src = sources or "Vdd vdd 0 3.3\nVin in 0 pulse(0 3.3 1n 100p 100p 4n 8n)"
    # Magic writes the global labels GND! and VDD! as '.global VDD GND'; ngspice reads node gnd as ground (0), so
    # the DUT's GND port needs no source (golden-capture run 46803785943: a 'Vgnd GND 0 0' failed every run).
    return f".include /work/out/{inc}\n{MIN_MODELS}\n{src}\n@XDUT@\n{analysis}"


def tb_case(case: Case, template: Deck, inc: str, cell: str, binds: str, deck: str) -> None:
    """Adds a testbench run of the Magic DUT ``inc`` to ``case``: template input/ref/<template>.cir."""
    case.decks.append(template)
    case.run += [f"tb {template.name} \"$(xdut out/{inc} {cell} {binds})\" {deck}", ng(deck, deck)]


# M9 R15: the testbench run of a layout DUT case. The reference deck is the deck Hefesto composes (simulation-netlist-
# preparation "Testbench composition": its title, options, DUT text, Xdut card, stimuli, the min tech's models as
# extra lines, saves and analysis, as `sim deck write` gives them) with Magic's DUT text in place of @DUT@ (run.sh
# tbdut), plus the control block; the Hefesto side composes the same deck with the `sim` lines of hv_testbench.
MODEL_EXTRAS = [f"sim extra add {{{line}}}" for line in MIN_MODELS.split("\n")]
INV_HV_BINDS = ["sim bind in in", "sim bind out out", "sim bind GND GND", "sim bind VDD vdd"]
BUF_HV_BINDS = ["sim bind A in", "sim bind Y out", "sim bind GND GND", "sim bind VDD vdd"]
TRAN_SOURCES = ["Vdd vdd 0 3.3", "Vin in 0 PULSE(0 3.3 1e-09 1e-10 1e-10 4e-09 8e-09)"]
TRAN_HV_SOURCES = ["sim source Vdd vdd 0 dc 3.3 -supply", "sim source Vin in 0 pulse 0 3.3 1n 100p 100p 4n 8n"]
SAVE_CARDS = {"default": ([], []), "all": ([], [".save all"]), "all+currents": ([".option savecurrents"], [".save all"]),
              "{v(out) v(in)}": ([], [".save v(out) v(in)"])}


def composed_deck(name: str, tb: str, xdut: str, sources: list[str], analysis: str, save: str = "default",
                  **deck) -> Deck:
    """The reference template of the deck Hefesto composes for testbench ``tb`` (no PDK, so no corner, .temp,
    .param or model lines): @DUT@ stands for the DUT text."""
    options, saves = SAVE_CARDS[save]
    body = "\n".join([*options, "@DUT@", xdut, *sources, MIN_MODELS, *saves, analysis])
    return Deck(name, body, title=f"* hefesto testbench {tb} corner ", **deck)


def tb_composed(case: Case, template: Deck, dut: str, label: str) -> None:
    """Adds the reference run ``label`` of ``template`` with Magic's DUT text out/<dut>."""
    case.decks.append(template)
    case.run += [f"tbdut {template.name} out/{dut} {label}", ng(label, label)]


def layout_case(case_id: str, capability: str, requirements: list[str], description: str, cell: str,
                steps: list[tuple[str, str]], hefesto: list[str], edit: list[str] = (),
                files: dict | None = None) -> Case:
    files = {"restest.tech": rescmd_cases.TECH, "inv.mag": inv_mag(more=MID), **(files or {}),
             "dut.tcl": magic_script(cell, steps, edit)}
    run = ["magic_run /work/input/dut.tcl", *(f"[ -f out/{t} ] || echo '{t}: not written' >> out/messages.txt"
                                             for _, t in steps)]
    outputs = [(t, f"out/{t}", "bytes", []) for _, t in steps] + [("magic.txt", "out/magic.txt", "bytes", [MAGIC_BUILD_MASK])]
    return Case(case_id, capability, requirements, description, [], run, outputs, hefesto, files,
                reason=LAYOUT, magic=True)


# --- SIM-NET: simulation-netlist-preparation -----------------------------------------------------------

def net_layout_cases() -> list[Case]:
    out = []
    c = layout_case("SIM-NET-01", NET, ["Layout DUT netlist generation"],
                    "Min-tech inverter inv (technology restest of the NL-RES cases); an edit after extraction; sim run "
                    "with source layout inv: re-extraction, then the DUT text against Magic's ext2spice with the "
                    "forced settings (mode c).", "inv", [("c", "inv-before.spice"), ("c", "inv.spice")],
                    [*LAYOUT_SETUP.format(cell="inv").splitlines(), "sim testbench new net01", *HV_DUT.splitlines(),
                     "sim dut layout inv -parasitics c", "sim deck write out/deck-before.spice",
                     "hv_dut out/deck-before.spice out/inv-before.spice", "extract all", "box 0 30 4 34",
                     "paint metal1", *INV_HV_BINDS, *TRAN_HV_SOURCES, *MODEL_EXTRAS, "sim analysis add tran 10p 10n",
                     "sim deck write out/deck.spice", "hv_dut out/deck.spice out/inv.spice",
                     "set job [hv_run tran]", "sim export $job out/tran.raw -format raw",
                     "hv_put v_out_end [hv_last $job v(out)]"],
                    edit=["box 0 30 4 34", "paint metal1"])
    tb_composed(c, composed_deck("tb", "net01", "Xdut in out GND vdd inv", TRAN_SOURCES, ".tran 1e-11 1e-08",
                                 plots=["tran1"], raw="tran.raw", echoes=[("v_out_end", f"v(out)[{END}]")]),
                "inv.spice", "tran")
    c.outputs += [raw_out("tran.raw"), VALUES, EXITS]
    out.append(c)
    c = layout_case("SIM-NET-02", NET, ["Parasitic modes"],
                    "The same cell in parasitic modes none, c and rc (extresist): the three DUT texts against Magic; "
                    "rc has overlay resistor lines (R0 a.t0 a.n0 2.0005 style).", "inv",
                    [("none", "inv-none.spice"), ("c", "inv-c.spice"), ("rc", "inv-rc.spice")],
                    [*LAYOUT_SETUP.format(cell="inv").splitlines(), "sim testbench new net02", *HV_DUT.splitlines(),
                     *[line for m in ("none", "c", "rc") for line in
                       (f"sim dut layout inv -parasitics {m}", f"sim deck write out/deck-{m}.spice",
                        f"hv_dut out/deck-{m}.spice out/inv-{m}.spice")]])
    out.append(c)
    c = layout_case("SIM-NET-03", NET, ["Net name map"],
                    "Cell buf: two instances of inv (inv_0, inv_1), save mode all: the net-name map; the vector "
                    "list from reference ngspice (display), sorted (Q-SIM-6, task 3.8).", "buf",
                    [("c", "buf.spice")],
                    ["sim testbench new net03", "sim dut layout buf", "sim save all", *BUF_HV_BINDS, *TRAN_HV_SOURCES,
                     *MODEL_EXTRAS, "sim analysis add tran 10p 10n", "set job [hv_run tran]",
                     "sim export $job out/tran.raw -format raw",
                     # ngspice's `display` lists the stored names: v(<node>) is <node>, i(<src>) is <src>#branch
                     # (simulation-analyses-and-results "Final vector retrieval"; `sim vectors` gives display names)
                     "set names [lmap n [sim vectors $job tran1] { if {[regexp {^v\\((.*)\\)$} $n -> x]} { set x } "
                     "elseif {[regexp {^i\\((.*)\\)$} $n -> x]} { string cat $x #branch } else { set n } }]",
                     "set f [open out/vectors.txt w]; puts $f [join [lsort $names] \\n]; close $f"],
                    files={"buf.mag": buf_mag()})
    tb_composed(c, composed_deck("tb", "net03", "Xdut in out GND vdd buf", TRAN_SOURCES, ".tran 1e-11 1e-08", "all",
                                 plots=["tran1"], raw="tran.raw", control=["run", "display"]), "buf.spice", "tran")
    c.run.append("sed -n 's/^  *\\([^ ][^:]*[^ ]\\) *: .*/\\1/p' runs/tran.log | sort > out/vectors.txt")
    c.outputs += [raw_out("tran.raw"), text_out("vectors.txt"), EXITS]
    out.append(c)
    labels = {"A": ("metal1", 0, -8), "a": ("metal1", 300, 6), "GND!": ("metal1", -6, -2), "VDD!": ("metal1", -6, 18)}
    c = layout_case("SIM-NET-04", NET, ["Case-collision handling"],
                    "DUT with labels A and a on different nets (Q-SIM-6): Magic's DUT text; the renamed deck lines, the "
                    "warning text and the map entries are Hefesto's; reference ngspice merges the two names.",
                    "inv", [("c", "inv.spice")],
                    [*LAYOUT_SETUP.format(cell="inv").splitlines(), "sim testbench new net04", *HV_DUT.splitlines(),
                     "sim dut layout inv", "sim bind A in", "sim bind a out", "sim bind GND GND", "sim bind VDD vdd",
                     *TRAN_HV_SOURCES, *MODEL_EXTRAS, "sim analysis add op", "sim deck write out/deck.spice",
                     "hv_dut out/deck.spice out/inv.spice", "set j [hv_run op]",
                     "catch {sim export $j out/op.raw -format raw}"],
                    files={"inv.mag": inv_mag(labels)})
    c.run.append("dutinc out/inv.spice out/inv.inc")
    tb_case(c, Deck("tb", layout_tb("tb", "inv.inc", ".op"), ["op1"], raw="op.raw"), "inv.inc", "inv",
            "A=in a=out GND=GND VDD=vdd", "op")
    c.outputs += [raw_out("op.raw"), MESSAGES, EXITS]
    out.append(c)
    # M9 R15: `sim run` has no -regenerate option (simulation-command "Subcommand table"; the re-run of a stored job
    # with "regenerate" is flagged for the spec team, tasks.md 13.4), so the Hefesto side runs the testbench before
    # and after the edit and writes the DUT text of the deck each run sends (hv_dut), as SIM-NET-01 does.
    c = layout_case("SIM-NET-12", NET, ["Deck delivery"],
                    "A job re-run after a layout change, with and without regenerate: the DUT text before and after "
                    "the edit (the deck hash of each re-run is Hefesto's).", "inv",
                    [("c", "inv-before.spice"), ("c", "inv-after.spice")],
                    [*LAYOUT_SETUP.format(cell="inv").splitlines(), "sim testbench new net12", *HV_DUT.splitlines(),
                     "sim dut layout inv -parasitics c", "sim analysis add op",
                     "sim deck write out/deck-before.spice", "hv_dut out/deck-before.spice out/inv-before.spice",
                     "set a [hv_run before]", "extract all", "box 0 30 4 34", "paint metal1",
                     "sim deck write out/deck-after.spice", "hv_dut out/deck-after.spice out/inv-after.spice",
                     "set b [hv_run after]"],
                    edit=["box 0 30 4 34", "paint metal1"])
    out.append(c)
    return out


def net_cases() -> list[Case]:
    out = net_layout_cases()
    inv = (".subckt inv A Y VPWR VGND\nX1 Y A VGND VGND sky130_fd_pr__nfet_01v8 w=0.65 l=0.15\n"
           "X2 Y A VPWR VPWR sky130_fd_pr__pfet_01v8_hvt w=1 l=0.15\n.ends")
    composed = (f"{SKY130_LIB.format(corner='tt')}\n{inv}\nVdd vdd 0 1.8\nVin in 0 pulse(0 1.8 1n 100p 100p 5n 10n)\n"
                "Xdut in out vdd VGND inv\n.tran 10p 20n")
    out.append(Case(
        "SIM-NET-05", NET, ["Testbench composition", "Stimulus definitions"],
        "sky130A inv testbench with bindings for 3 of 4 ports (VGND unbound): the composed deck text, byte for "
        "byte, is Hefesto's; the reference runs the equivalent deck (inv.spice) and gives its vectors.",
        [Deck("tb", composed, ["tran1"], echoes=[("v_out_end", f"v(out)[{END}]")])],
        [ng("tb", "tb", "sky130")], [raw_out("tb.raw"), VALUES, MESSAGES, EXITS],
        ["sim testbench new net05", "sim pdk sky130A", "sim dut netlist input/inv.spice inv", "sim bind A in",
         "sim bind Y out", "sim bind VPWR vdd", "sim source Vdd vdd 0 dc 1.8 -supply",
         "sim source Vin in 0 pulse 0 1.8 1n 100p 100p 5n 10n", "sim analysis add tran 10p 20n",
         "sim deck write out/deck.spice"],
        files={"inv.spice": "* sky130 inverter (Hefesto-authored)\n" + inv + "\n"}, pdks=["sky130"], reason=PDKSET))
    sources = ("Vp p 0 pulse(0 1 1n 100p 100p 2n 5n)\nRp p 0 1k\nVs s 0 sin(0.5 1 100meg 1n 1e7 45)\nRs s 0 1k\n"
               "Vw w 0 pwl(0 0 1n 1 2n 0.5 3n 0)\nRw w 0 1k\nVa a 0 dc 0.9 ac 1 0\nRa a b 1k\nCa b 0 1p")
    out.append(Case(
        "SIM-NET-06", NET, ["Stimulus definitions"],
        "Sources pulse, sin with all 6 parameters, pwl with 4 points, dc+ac; an invalid pwl (odd value count): the "
        "emitted lines and validation errors are Hefesto's; the reference gives the waveforms and ngspice's "
        "message for the invalid pwl.",
        [Deck("sources", sources + "\n.tran 10p 10n", ["tran1"]),
         Deck("acsrc", sources + "\n.ac dec 5 1meg 1g", ["ac1"]),
         Deck("badpwl", "Vw w 0 pwl(0 0 1n)\nRw w 0 1k\n.tran 10p 2n", raw="-")],
        [ng("sources", "sources"), ng("acsrc", "acsrc"), ng("badpwl", "badpwl")],
        [raw_out("sources.raw"), raw_out("acsrc.raw"), MESSAGES, EXITS],
        ["sim testbench new net06", "sim source Vp p 0 pulse 0 1 1n 100p 100p 2n 5n",
         "sim source Vs s 0 sin 0.5 1 100meg 1n 1e7 45", "sim source Vw w 0 pwl 0 0 1n 1 2n 0.5 3n 0",
         "sim source Va a 0 dc 0.9 ac 1 0", "catch {sim source Vx x 0 pwl 0 0 1n} err", "puts $err",
         "catch {sim deck} r; puts $r"], reason=WHOLE))
    out.append(net07())
    out += net_more_cases()
    return out


def net07() -> Case:
    gf = (GF180_LIB.format(corner="typical") + "\nVd d 0 3.3\nVg g 0 3.3\nVm d d1 0\n"
          "X1 d1 g 0 0 nfet_03v3 w=1u l=0.28u\n.op")
    sky = (SKY130_LIB.format(corner="tt") + "\nVd d 0 1.8\nVg g 0 1.8\nVm d d1 0\n"
           "X1 d1 g 0 0 sky130_fd_pr__nfet_01v8 w=1 l=0.15\n.op")
    ihp = (IHP_LIB.format(corner="mos_tt") + "\nVd d 0 1.2\nVg g 0 1.2\nVm d d1 0\n"
           "XM1 d1 g 0 0 sg13_lv_nmos w=1u l=0.13u ng=1\n.op")
    decks = [Deck("sky130", sky, ["op1"], echoes=[("sky130_id", "i(Vm)")]),
             Deck("gf180", gf, ["op1"], echoes=[("gf180_id", "i(Vm)")]),
             Deck("ihp", ihp, ["op1"], echoes=[("ihp_id", "i(Vm)")])]
    return Case(
        "SIM-NET-07", NET, ["Simulation model descriptor in the PDK store", "PDK initialisation commands"],
        "sky130A, gf180mcuD and sg13g2 default corners: the model lines and init commands of each descriptor; a "
        "successful reference-ngspice run of the same deck (drain current of one nfet).", decks,
        [ng("sky130", "sky130", "sky130"), ng("gf180", "gf180", "gf180"), ng("ihp", "ihp", "ihp")],
        [VALUES, EXITS],
        ["sim testbench new net07", *(line for pdk in ("sky130A", "gf180mcuD", "sg13g2") for line in
         (f"sim pdk {pdk}", "sim corner",
          f"catch {{set f [open out/deck-{pdk}.spice w]; puts $f [sim deck]; close $f}}"))],
        pdks=["sky130", "gf180", "ihp"], reason=PDKSET)


def net_more_cases() -> list[Case]:
    out = []
    imported = ('.include "models/local.lib"\n.include "$PDK_ROOT/sky130A/libs.tech/combined/continuous/nothing.spice"\n'
                "X1 a 0 rload\nV1 a 0 1\n.op")
    resolved = ".include /work/input/models/local.lib\nX1 a 0 rload\nV1 a 0 1\n.op"
    out.append(Case(
        "SIM-NET-08", NET, ["Model library resolution"],
        "Imported netlist with a relative .include, a $PDK_ROOT/... path and a $MYLIB/... path: the rewritten "
        "absolute paths and the error for $MYLIB are Hefesto's; the reference runs the rewritten deck and shows "
        "ngspice's message for an unresolved $MYLIB include.",
        [Deck("resolved", resolved, ["op1"], echoes=[("i_v1", "i(V1)")]),
         Deck("mylib", '.include "$MYLIB/x.lib"\nV1 a 0 1\nR1 a 0 1k\n.op', raw="-")],
        [ng("resolved", "resolved"), ng("mylib", "mylib")], [VALUES, MESSAGES, EXITS],
        ["sim testbench new net08", "sim dut netlist input/imported.spice top", "catch {sim deck} r; puts $r",
         "set f [open input/mylib.spice w]; puts $f {.include \"$MYLIB/x.lib\"}; close $f",
         "catch {sim dut netlist input/mylib.spice top; sim deck} err", "puts $err"],
        files={"imported.spice": imported + "\n", "models/local.lib": ".subckt rload a b\nR1 a b 1k\n.ends\n"},
        reason=WHOLE))
    points = [(c, t, s) for c in ("tt", "ss") for t in ("27", "-40") for s in ("1.0", "0.9")]
    decks = [Deck(f"p_{c}_{t.replace('-', 'm')}_{s.replace('.', 'p')}",
                  sky130_inverter(c, f"{1.8 * float(s):.2f}", t), ["tran1"],
                  echoes=[(f"v_out_end_{c}_{t.replace('-', 'm')}_{s.replace('.', 'p')}", f"v(out)[{END}]")], raw="-")
             for c, t, s in points]
    out.append(Case(
        "SIM-NET-09", NET, ["Corners"],
        "Sweep tt,ss x 27,-40 x supply 1.8 V x 1.0,0.9: the job names and the pairwise deck differences are "
        "Hefesto's; the reference runs the eight point decks.", decks,
        [ng(d.name, d.name, "sky130") for d in decks], [VALUES, EXITS],
        ["sim testbench new net09", "sim pdk sky130A", "sim dut none input/p_tt_27_1p0.cir",
         "sim corner sweep tt,ss -temp 27,-40 -supply 1.0,0.9", "foreach j [sim run -all -wait] {puts $j}"],
        pdks=["sky130"], reason=PDKSET))
    out.append(Case(
        "SIM-NET-10", NET, ["Deck validation and sanitisation"],
        "Imported netlists with '.control ... shell ls ... .endc' and with '.control run plot .endc' (Q-SIM-9): the "
        "errors and the stripped-section warning are Hefesto's; the reference runs the final (stripped) deck.",
        [div_deck("final")], [ng("final", "final")], [raw_out("final.raw"), VALUES, EXITS],
        ["sim testbench new net10", "catch {sim dut none input/shell.cir; sim run -wait} err", "puts $err",
         "sim dut none input/plot.cir", "set job [lindex [sim run -wait] 0]",
         "sim export $job out/final.raw -format raw"],
        files={"shell.cir": "* shell\n" + DIV + "\n.control\nshell ls\n.endc\n.end\n",
               "plot.cir": "* plot\n" + DIV + "\n.control\nrun\nplot v(out)\n.endc\n.end\n"}, reason=WHOLE))
    out.append(Case(
        "SIM-NET-11", NET, ["Raw decks", "Deck delivery"],
        "A raw deck with no analysis (Hefesto's error); the raw deck RC1 passed unchanged (its SHA-256); the "
        "reference runs both.", [Deck("noan", "V1 a 0 1\nR1 a 0 1k", raw="-"), rc1_deck()],
        [ng("noan", "noan"), ng("rc1", "rc1"),
         "echo \"deck_sha256,$(sha256sum input/rc1.cir | cut -d' ' -f1)\" >> out/values.csv"],
        [raw_out("rc1.raw"), VALUES, MESSAGES, EXITS],
        ["sim testbench new net11", "sim dut none input/noan.cir", "hv_run noan",
         *hef_run(rc1_deck()),
         "set c [open sim/$job/job.json]; regexp {\"deckSha256\": \"([0-9a-f]+)\"} [read $c] -> sha; close $c",
         "hv_put deck_sha256 $sha"], reason=WHOLE))
    return out


# --- SIM-RES and SIM-RUN: simulation-analyses-and-results ----------------------------------------------

ANALYSIS_CIRCUIT = "V1 in 0 dc 1 ac 1\nR1 in out 1k\nC1 out 0 1p\nR2 out 0 10k\nV2 b 0 1\nR3 b out 5k"
ANALYSES = [("op", ".op", ["op1"]), ("dc", ".dc V1 0 1 0.25 V2 0 1 0.5", ["dc1"]),
            ("ac", ".ac dec 10 1 1g", ["ac1"]), ("tran", ".tran 1p 10n 1n 10p uic", ["tran1"]),
            ("noise", ".noise v(out) V1 dec 10 1 1g", ["noise1", "noise2"]), ("tf", ".tf v(out) V1", ["tf1"])]
BAD_ANALYSES = [("tran0", ".tran 0 10n"), ("acdec0", ".ac dec 0 1 1g"), ("dcsrc", ".dc V9 0 1 0.1"),
                ("noisesrc", ".noise v(out) V9 dec 10 1 1g"), ("tfsrc", ".tf v(out) V9"), ("trannegative", ".tran 1p -1n")]


def res_cases() -> list[Case]:
    out = []
    decks = [Deck(n, f"{ANALYSIS_CIRCUIT}\n{card}", plots) for n, card, plots in ANALYSES]
    out.append(single("SIM-RES-01", RES, ["Supported analyses"],
                      "One testbench per analysis type (op, nested dc, ac dec, tran with tstart/tmax/uic, noise, tf): "
                      "the emitted cards are Hefesto's; the plot names and vector lists (raw headers) and values "
                      "against reference ngspice.", decks,
                      [line for n, _, _ in ANALYSES for line in hef_raw(f"res01_{n}", n)], WHOLE))
    decks = [Deck(n, f"{ANALYSIS_CIRCUIT}\n{card}", raw="-") for n, card in BAD_ANALYSES]
    out.append(single("SIM-RES-02", RES, ["Supported analyses"],
                      "Invalid parameters for each analysis: the error texts are Hefesto's validation; the reference "
                      "gives ngspice's messages for the same cards.", decks,
                      ["sim testbench new res02", *(f"catch {{sim analysis add {card[1:]}}} err; puts $err"
                                                     for _, card in BAD_ANALYSES)],
                      WHOLE, outputs=[MESSAGES, EXITS]))
    # A diode switched by a 1 fs edge under tolerances no float can meet: the step shrinks until ngspice gives
    # up ('Timestep too small'). (A source diverging at 1 ns, golden-capture run 46802470829, still completed.)
    stiff = ("V1 in 0 pulse(0 5 1n 1f 1f 1n 2n)\nR1 in out 1\nD1 out 0 dmod\nC1 out 0 1f\n.model dmod d is=1e-14\n"
             ".options reltol=1e-20 abstol=1e-30 vntol=1e-30 chgtol=1e-40\n.tran 1p 10n")
    out.append(single("SIM-RES-03", RES, ["Job lifecycle"],
                      "A deck failing with 'Timestep too small': the final state, the diagnostic and the partial data "
                      "(the reference's messages and the plot it keeps).",
                      [Deck("stiff", stiff, ["tran1"], echoes=[("t_last", f"time[{END}]")])],
                      # M9 R11 integration: the job now ends failed ("Convergence failure"), so `sim run -wait`
                      # returns an error the script catches.
                      ["sim testbench new res03", "sim dut none input/stiff.cir", "catch {sim run -wait}",
                       "set job [lindex [sim jobs] 0]", "catch {sim export $job out/stiff.raw -format raw}"],
                      WHOLE, outputs=[VALUES, MESSAGES, EXITS]))
    out.append(single("SIM-RUN-03", RES, ["Progress reporting"],
                      "An .op + .tran job, then the same job run 3 more times in one engine: the status strings and "
                      "derived progress (Q-SIM-14) are Hefesto's; the reference gives both plots.",
                      [Deck("optran", RC1 + "\n.op", ["op1", "tran1"], control=["op", "tran 1p 10n"],
                            echoes=[("v_out_end", f"v(out)[{END}]")])],
                      ["sim testbench new run03", "sim dut none input/optran.cir", "set f [open out/progress.txt w]",
                       "for {set k 0} {$k < 4} {incr k} {set j [sim run]; while {[lindex [sim status $j] 0] ni "
                       "{completed failed cancelled}} {puts $f \"$k [sim status $j]\"}}", "close $f",
                       "sim export $j out/optran.raw -format raw"], SPECFIXED))
    out.append(single("SIM-RES-04", RES, ["Pause, resume and cancel"],
                      "RC1 with tstop 100 ns paused at about 40 ns and resumed: the time vector is monotonic and the "
                      "vectors equal the uninterrupted reference run.",
                      [rc1_deck("rc1", RC1_CIRCUIT + "\n.tran 100p 100n")],
                      ["sim testbench new res04", "sim dut none input/rc1.cir", "set j [sim run]",
                       "while {[lindex [sim status $j] 1] < 0.4 && [lindex [sim status $j] 0] ni {completed failed cancelled}} "
                       "{after 1}", "catch {sim pause $j}", "after 100",
                       "catch {sim resume $j}", "while {[lindex [sim status $j] 0] ni {completed failed cancelled}} {after 10}",
                       "sim export $j out/rc1.raw -format raw"], SPECFIXED))
    out.append(single("SIM-RES-05", RES, ["Final vector retrieval"],
                      "tran with a voltage source Vdd: the stored raw name vdd#branch and the display name i(vdd).",
                      [Deck("vdd", "Vdd vdd 0 1.8\nR1 vdd out 1k\nC1 out 0 1p\n.tran 10p 5n", ["tran1"],
                            echoes=[("i_vdd_end", f"i(Vdd)[{END}]")])],
                      hef_raw("res05", "vdd"), WHOLE))
    out += res_more_cases()
    return out


RES06_MODES = {"default": "default", "all": "all", "currents": "all+currents", "list": "{v(out) v(in)}"}


def res06() -> Case:
    lines = []
    for label, mode in RES06_MODES.items():
        lines += [f"sim testbench new res06_{label}", "sim dut layout buf", f"sim save {mode}", *BUF_HV_BINDS,
                  *TRAN_HV_SOURCES, *MODEL_EXTRAS, "sim analysis add tran 10p 5n", f"set j [hv_run {label}]",
                  f"sim export $j out/{label}.raw -format raw"]
    c = layout_case("SIM-RES-06", RES, ["Saved vectors and memory budget"],
                    "Save modes default, all, all+currents and a list on cell buf: the vector lists (raw headers).",
                    "buf", [("c", "buf.spice")], lines, files={"buf.mag": buf_mag()})
    for label, mode in RES06_MODES.items():
        tb_composed(c, composed_deck(f"tb_{label}", f"res06_{label}", "Xdut in out GND vdd buf", TRAN_SOURCES,
                                     ".tran 1e-11 5e-09", mode, plots=["tran1"], raw=f"{label}.raw"),
                    "buf.spice", label)
    c.outputs += [*(raw_out(f"{m}.raw") for m in RES06_MODES), EXITS]
    return c


def res_more_cases() -> list[Case]:
    out = [res06()]
    ladder = "\n".join(["V1 n0 0 1"] + [f"R{i} n{i - 1} n{i} 1" for i in range(1, 1001)] + ["R0 n1000 0 1", ".tran 1n 100n"])
    out.append(single("SIM-RES-07", RES, ["Saved vectors and memory budget"],
                      "iPad job with 1000 saved vectors and budget 512 MiB: the cancel point and the diagnostic. "
                      "Reference: the number of vectors and points of the deck.",
                      [Deck("ladder", ladder, ["tran1"], raw="-",
                            echoes=[("points", "length(time)"), ("v_n500_end", f"v(n500)[{END}]")])],
                      hef_raw("res07", "ladder"), "iPadOS only", outputs=[VALUES, EXITS]))
    out.append(single("SIM-RES-08", RES, ["Result storage"],
                      "A completed job: the folder listing, job.json content and log.txt prefixes are Hefesto's; "
                      "the reference gives the stored vectors.", [div_deck()],
                      [*hef_raw("res08", "div"), "puts [glob -tails -directory sim/$job *]"], SPECFIXED))
    out.append(res09())
    out.append(single("SIM-RES-10", RES, ["CSV export"],
                      "CSV export of RC1 tran and of an ac plot in reim and dbphase: the CSV bytes follow the spec; "
                      "the reference gives the exported vectors.",
                      [rc1_deck(), Deck("ac", ANALYSIS_CIRCUIT + "\n.ac dec 10 1 1g", ["ac1"])],
                      ["sim testbench new res10", "sim dut none input/rc1.cir", "set a [lindex [sim run -wait] 0]",
                       "sim export $a out/rc1.csv -format csv", "sim dut none input/ac.cir",
                       "set b [lindex [sim run -wait] 0]", "sim export $b out/ac-reim.csv -format csv -mode reim",
                       "sim export $b out/ac-dbphase.csv -format csv -mode dbphase"], WHOLE))
    out.append(res11())
    out.append(res12())
    return out


LOADS = ["v(out)", "v(out)", f"v(out)[{END}]", f"v(out)[{END}]", "mag(v(out)[10])", "mag(v(out)[10])"]


def res09() -> Case:
    decks = []
    for name, body, plot in (("op", DIV, "op1"), ("tran", RC1, "tran1"),
                             ("ac", ANALYSIS_CIRCUIT + "\n.ac dec 10 1 1g", "ac1")):
        decks.append(Deck(f"{name}-bin", body, [plot]))
        decks.append(Deck(f"{name}-ascii", RC1_ASCII if name == "tran" else body, [plot], ascii=True))
    load = ".control\nset numdgt=12\n" + "\n".join(
        f"load /work/out/{d.name}.raw\nlet hv_{d.name.replace('-', '_')} = {e}\necho \"CSV load_{d.name},$&hv_{d.name.replace('-', '_')}\""
        for d, e in zip(decks, LOADS)) + "\n.endc"
    c = single("SIM-RES-09", RES, ["Raw file format"],
               "Hefesto raw files (binary and ASCII) of op, tran and ac plots: compared with reference ngspice 'write' "
               "output excluding Date:/Command: (Q-SIM-17); reference ngspice 'load' + print of each file.", decks,
               ["sim testbench new res09", *(line for d in decks for line in hef_run(d)),
                *(f"hv_put load_{d.name} {tcl_value(e, f'[sim import out/{d.name}.raw]')}" for d, e in zip(decks, LOADS))],
               WHOLE)
    c.files["ref/load.cir"] = f"* load the written raw files\n{DECK_HEADER}{load}\n.end\n"
    c.run.append("ng load load")
    return c


def res11() -> Case:
    multi = Deck("multi", RC1 + "\n.op", ["op1", "tran1"], control=["op", "tran 1p 10n"])
    decks = [Deck("tran47", RC1, ["tran1"]), Deck("tran47a", RC1_ASCII, ["tran1"], ascii=True),
             Deck("acnopad", ANALYSIS_CIRCUIT + "\n.ac dec 10 1 1g", ["ac1"], control=["set nopadding", "run"]),
             Deck("acpad", ANALYSIS_CIRCUIT + "\n.ac dec 10 1 1g", ["ac1"]), multi]
    imports = ["tran47", "tran47a", "acnopad", "acpad", "multi", "trunc"]
    load = ".control\nset numdgt=12\n" + "\n".join(
        f"load /work/out/{n}.raw\necho \"CSV plots_{n},$curplot\"" for n in imports) + "\n.endc"
    c = single("SIM-RES-11", RES, ["Raw file import"],
               "Import raw files: ngspice 47 binary and ASCII, padded and unpadded (set nopadding), multi-plot, and a "
               "truncated binary file; the reference 'load' of each (plot names, errors). Files of ngspice 30 and 42 "
               "are not producible in the capture image (only the pinned 47 build): not captured.", decks,
               ["sim testbench new res11", *(f"catch {{sim import out/{n}.raw}} r; puts $r" for n in imports)], WHOLE)
    c.files["ref/load.cir"] = f"* load the raw files\n{DECK_HEADER}{load}\n.end\n"
    c.run += ["head -c 3000 out/tran47.raw > out/trunc.raw", "ng load load"]
    c.outputs = [*(raw_out(f"{n}.raw") for n in imports[:-1]), ("trunc.raw", "out/trunc.raw", "bytes", [DATE_MASK]), VALUES, MESSAGES, EXITS]
    # M9 R13: the Hefesto side truncates its own exported tran47.raw as run.sh does (head -c 3000).
    c.hefesto = [*c.hefesto, *compared_runs(c),
                 "file copy -force out/tran47.raw out/trunc.raw",
                 "set f [open out/trunc.raw r+]; chan truncate $f 3000; close $f",
                 "catch {sim import out/trunc.raw} r; puts $r"]
    return c


def res12() -> Case:
    tri = "V2 tri 0 pwl(0 0 1n 1 2n 0 3n 1 4n 0)\nR2 tri 0 1k"
    measures = ["meas tran tri_cross when v(tri)=0.5 cross=3", "meas tran tri_avg avg v(tri) from=0 to=4n",
                "meas tran tri_rms rms v(tri) from=0 to=4n", "meas tran out_avg avg v(out) from=0 to=10n",
                "meas tran out_rms rms v(out) from=0 to=10n",
                "meas tran tdelay trig v(in) val=0.5 rise=1 targ v(out) val=0.5 rise=1"]
    names = ["tri_cross", "tri_avg", "tri_rms", "out_avg", "out_rms", "tdelay"]
    deck = Deck("meas", f"{RC1}\n{tri}", ["tran1"], raw="-",
                control=["run", *measures], echoes=[(n, n) for n in names])
    return single("SIM-RES-12", RES, ["Waveform measurements"],
                  "Measurements on a triangle vector and on RC1 v(out): cross, avg, rms and trig/targ against "
                  "reference ngspice meas.", [deck],
                  ["sim testbench new res12", "sim dut none input/meas.cir", "set j [hv_run meas]",
                   "hv_put tri_cross [sim measure $j tran1 cross v(tri) 0.5 3 0]",
                   "hv_put tri_avg [sim measure $j tran1 avg v(tri) 0 4n]",
                   "hv_put tri_rms [sim measure $j tran1 rms v(tri) 0 4n]",
                   "hv_put out_avg [sim measure $j tran1 avg v(out) 0 10n]",
                   "hv_put out_rms [sim measure $j tran1 rms v(out) 0 10n]",
                   "hv_put tdelay [sim measure $j tran1 delay v(in) 0.5 1 1 v(out) 0.5 1 1]"],
                  WHOLE, outputs=[VALUES, EXITS])


# --- SIM-UI: simulation-ui-and-crossprobe --------------------------------------------------------------

# SIM-UI-03, Hefesto side (M9, task 17.2): the trace of the reference deck `big` (1 000 000 points, 0 V but sample
# 400 000 at 1.8 V) written by the script as an ASCII raw file, imported, and drawn as the waveform viewer draws it in
# an 800-pixel-wide panel (`sim vector -columns 800`: one `{column lo hi}` span per pixel column); column_max is the
# highest span drawn.
UI03_TRACE = [
    "# the trace: written as an ASCII raw file (blocks of 10 000 points) and imported (sim import); its spans at",
    "# 800 px (sim vector -columns)",
    "set f [open trace.raw w]",
    'puts -nonewline $f "Title: SIM-UI-03\\nDate: Thu Jan  1 00:00:00 1970\\nPlotname: Transient Analysis\\n'
    'Flags: real\\nNo. Variables: 2\\nNo. Points: 1000000\\nVariables:\\n\\t0\\ttime\\ttime\\n'
    '\\t1\\tv(a)\\tvoltage\\nValues:\\n"',
    "for {set i 0} {$i < 1000000} {incr i} {",
    "  append block \" $i\\t${i}e-12\\n\\t[expr {$i == 400000 ? 1.8 : 0}]\\n\\n\"",
    "  if {$i % 10000 == 9999} { puts -nonewline $f $block; set block {} }",
    "}",
    "close $f",
    "set trace [sim import trace.raw]",
    "set spans [sim vector $trace [hv_plot $trace] v(a) -columns 800]",
    "set top [lindex $spans 0 2]",
    "foreach span $spans { if {[lindex $span 2] > $top} { set top [lindex $span 2] } }",
    "hv_put column_max $top",
]


def ui_cases() -> list[Case]:
    out = []
    out.append(Case(
        "SIM-UI-01", UI, ["Waveform viewer layout"],
        "Two corner jobs (tt, ss) in one panel and a frequency plot added to a time panel: the legend texts and the "
        "error text are Hefesto's; the reference gives both jobs' vectors.",
        [sky130_tran_deck("inv_tt", "tt"), sky130_tran_deck("inv_ss", "ss")],
        [ng("inv_tt", "inv_tt", "sky130"), ng("inv_ss", "inv_ss", "sky130")],
        [raw_out("inv_tt.raw"), raw_out("inv_ss.raw"), VALUES, EXITS],
        ["sim testbench new ui01", "sim pdk sky130A", "sim dut none input/inv_tt.cir",
         "sim corner sweep tt,ss -temp 27", "set jobs [sim run -all -wait]",
         "foreach j $jobs {catch {sim view trace add $j tran1 v(out) -panel 0}}"], pdks=["sky130"], reason=PDKSET))
    out.append(single("SIM-UI-02", UI, ["Axes, units and complex display"],
                      "A 0-20 ns panel and an ac panel 1 Hz-1 GHz: the tick labels and default axis modes are "
                      "Hefesto's; the reference gives the plotted vectors.",
                      [Deck("tran", RC1_CIRCUIT + "\n.tran 10p 20n", ["tran1"]),
                       Deck("ac", ANALYSIS_CIRCUIT + "\n.ac dec 10 1 1g", ["ac1"])],
                      [*hef_raw("ui02", "tran"), "catch {sim view trace add $job tran1 v(out)}", "catch {sim view fit}"],
                      SPECFIXED))
    # M9 (task 17.2): the reference echoes vecmax(v) through `extra`, so the Hefesto side's column_max is the
    # viewer's rendering (UI03_TRACE), not an echo of the engine's.
    big = Deck("big", "V1 a 0 0\nR1 a 0 1\n.op", raw="-",
               control=["let v = vector(1000000) * 0", "let v[400000] = 1.8"],
               extra=["let hv_column_max = vecmax(v)", 'echo "CSV column_max,$&hv_column_max"'])
    ui03 = single("SIM-UI-03", UI, ["Waveform rendering performance"],
                  "A 1 000 000-point trace with a single 1.8 V sample at 800 px: the rendered column max (1.8) "
                  "must be drawn; the reference computes the trace's maximum.", [big], UI03_TRACE, SPECFIXED,
                  outputs=[VALUES, EXITS])
    ui03.hefesto += compared_runs(ui03)  # exit.csv: the reference run of `big` (all_cases adds none: hv_ lines)
    out.append(ui03)
    out += ui_layout_cases()
    out.append(single("SIM-UI-07", UI, ["Viewer state persistence"],
                      "A saved view referencing a deleted job: the restored placeholder text is Hefesto's; the "
                      "reference gives the job's vectors.", [div_deck()],
                      [*hef_raw("ui07", "div"), "catch {sim view trace add $job op1 v(out)}"], SPECFIXED))
    return out


# hv_names <label> <raw file>: the variable names of the file's first plot, as run.sh's awk prints them (names.txt)
HV_NAMES = """proc hv_names {label file} {
  set f [open $file rb]; set on 0
  while {[gets $f line] >= 0} {
    if {[string match Binary:* $line]} { break }
    if {$on} { lappend ::hv_names "$label: [lindex $line 1]" }
    if {[string match Variables:* $line]} { set on 1 }
  }
  close $f
}"""
UI04_MODES = {"all": "all", "default": "default", "currents": "all+currents"}


def ui04() -> Case:
    lines = [*HV_NAMES.splitlines(), "set ::hv_names {}"]
    for label, mode in UI04_MODES.items():
        lines += [f"sim testbench new ui04_{label}", "sim dut layout buf", f"sim save {mode}", *BUF_HV_BINDS,
                  *TRAN_HV_SOURCES, *MODEL_EXTRAS, "sim analysis add tran 10p 5n", f"set j [hv_run {label}]",
                  "catch {sim probe inv_0/mid} r; puts $r", f"catch {{sim export $j out/{label}.raw -format raw}}"]
    c = layout_case("SIM-UI-04", UI, ["Probing a layout net", "Probing device currents"],
                    "Probe inv_0/mid in buf with save modes all and default; a device current with all+currents "
                    "(min-tech primitive; the sky130A wrapped device in tb-sky130): the vector names (Q-SIM-6, task "
                    "3.8) from the reference raw headers.", "buf", [("c", "buf.spice")], lines,
                    files={"buf.mag": buf_mag()})
    for label, mode in UI04_MODES.items():
        tb_composed(c, composed_deck(f"tb_{label}", f"ui04_{label}", "Xdut in out GND vdd buf", TRAN_SOURCES,
                                     ".tran 1e-11 5e-09", mode, plots=["tran1"], raw=f"{label}.raw"),
                    "buf.spice", label)
    sky = Deck("sky130", sky130_inverter().replace(".tran 10p 20n", ".options savecurrents\n.save all\n.tran 10p 5n"),
               ["tran1"], raw="sky130.raw")
    c.decks.append(sky)
    c.pdks = ["sky130"]
    c.run.append(ng("sky130", "sky130", "sky130"))
    c.run.append("for f in all default currents sky130; do awk -v m=$f '/^Binary:/ {exit} f {print m \": \" $2} "
                 "/^Variables:/ {f = 1}' out/$f.raw; done > out/names.txt")
    c.hefesto += [*compared_runs(c)[1:],
                  *(f"catch {{hv_names {m} out/{m}.raw}}" for m in (*UI04_MODES, "sky130")),
                  "set f [open out/names.txt w]; foreach n $::hv_names { puts $f $n }; close $f"]
    c.outputs += [text_out("names.txt"), EXITS]
    return c


def ui_layout_cases() -> list[Case]:
    out = [ui04()]
    c = layout_case("SIM-UI-05", UI, ["Operating-point annotation"],
                    "Op annotation of the inverter DUT (input low): the label texts are Hefesto's view-only records and "
                    "the saved .mag holds none; the reference gives the op node voltages.", "inv", [("c", "inv.spice")],
                    ["sim testbench new ui05", "sim dut layout inv", *INV_HV_BINDS,
                     "sim source Vdd vdd 0 dc 3.3 -supply", "sim source Vin in 0 dc 0", *MODEL_EXTRAS,
                     "sim analysis add op", "set j [hv_run op]", "sim export $j out/op.raw -format raw",
                     "hv_put v_out [hv_last $j v(out)]", "hv_put v_in [hv_last $j v(in)]",
                     "catch {sim annotate on $j}", "save inv", "catch {sim annotate off}"])
    tb_composed(c, composed_deck("tb", "ui05", "Xdut in out GND vdd inv", ["Vdd vdd 0 3.3", "Vin in 0 0"], ".op",
                                 plots=["op1"], raw="op.raw", echoes=[("v_out", "v(out)"), ("v_in", "v(in)")]),
                "inv.spice", "op")
    c.outputs += [raw_out("op.raw"), VALUES, EXITS]
    out.append(c)
    c = layout_case("SIM-UI-06", UI, ["Data feed to 3D overlays"],
                    "Mode rc on the inverter's 400x2 metal1 wire (restest: metal1 height 1.0, thickness 0.5): the "
                    "overlay dataset at 7.5 ns (I, Jw, J, interpolated V) is Hefesto's; the reference gives the node "
                    "voltages and resistor currents of the extresist network.", "inv", [("rc", "inv-rc.spice")],
                    ["sim testbench new ui06", "sim dut layout inv -parasitics rc", "sim save all+currents",
                     *INV_HV_BINDS, *TRAN_HV_SOURCES, *MODEL_EXTRAS, "sim analysis add tran 10p 10n",
                     "set j [hv_run rc]", "catch {sim cursor a 7.5n}", "sim export $j out/rc.raw -format raw",
                     "hv_put v_out_7p5n [hv_at $j v(out) 750]"])
    tb_composed(c, composed_deck("tb", "ui06", "Xdut in out GND vdd inv", TRAN_SOURCES, ".tran 1e-11 1e-08",
                                 "all+currents", plots=["tran1"], raw="rc.raw", control=["run", "linearize"],
                                 echoes=[("v_out_7p5n", "v(out)[750]")]), "inv-rc.spice", "rc")
    c.outputs += [raw_out("rc.raw"), VALUES, EXITS]
    out.append(c)
    return out


# --- SIM-CMD and SIM-XP ---------------------------------------------------------------------------------

NUMBERS = [("10ps", "10ps"), ("20NS", "20NS"), ("1meg", "1meg"), ("1m", "1m"), ("1.8V", "1.8V"), ("1x", "1x")]


def cmd_cases() -> list[Case]:
    out = []
    out.append(single("SIM-CMD-01", CMD, ["Command and option matching"],
                      "sim stat, sim s, sim frob, sim analysis add tran (missing arguments): the results and error "
                      "texts are Hefesto's (no reference-tool counterpart); the reference anchors the DIV job the "
                      "script runs.", [div_deck()],
                      ["sim testbench new cmd01", "sim dut none input/div.cir", "set j [lindex [sim run -wait] 0]",
                       *(f"catch {{{c}}} r; puts $r" for c in ("sim stat", "sim s", "sim frob",
                                                               "sim analysis add tran"))], SPECFIXED))
    script = ["sim testbench new inv_tran", "sim pdk sky130A", "sim dut netlist input/inv.spice inv", "sim bind A in",
              "sim bind Y out", "sim bind VPWR vdd", "sim bind VGND 0", "sim source Vdd vdd 0 dc 1.8 -supply",
              "sim source Vin in 0 pulse 0 1.8 1n 100p 100p 5n 10n", "sim analysis add tran 10p 20n",
              "set j [lindex [sim run -wait] 0]", "puts $j", "puts [sim status $j]",
              "sim export $j out/tb.raw -format raw"]
    inv = (".subckt inv A Y VPWR VGND\nX1 Y A VGND VGND sky130_fd_pr__nfet_01v8 w=0.65 l=0.15\n"
           "X2 Y A VPWR VPWR sky130_fd_pr__pfet_01v8_hvt w=1 l=0.15\n.ends")
    c = Case("SIM-CMD-02", CMD, ["Subcommand table", "Return values and errors in scripts"],
             "The 'Build and run a testbench' script (netlist DUT in place of the layout): the job id format and "
             "'sim status' result are Hefesto's; the reference runs the composed deck.",
             [Deck("tb", f"{SKY130_LIB.format(corner='tt')}\n{inv}\nVdd vdd 0 1.8\n"
                         "Vin in 0 pulse(0 1.8 1n 100p 100p 5n 10n)\nXdut in out vdd 0 inv\n.tran 10p 20n", ["tran1"])],
             [ng("tb", "tb", "sky130")], [raw_out("tb.raw"), EXITS], script,
             {"inv.spice": "* sky130 inverter (Hefesto-authored)\n" + inv + "\n"}, ["sky130"], PDKSET)
    out.append(c)
    numbers = Deck("numbers", "V1 a 0 1\nR1 a 0 1k\n.op", raw="-", control=["run"],
                   echoes=[(f"n{i}", text) for i, (_, text) in enumerate(NUMBERS)])
    out.append(single("SIM-CMD-03", CMD, ["Numeric argument syntax"],
                      "Numbers 10ps 20NS 1meg 1m 1.8V 1x: the values reference ngspice's number parser gives (a 'let' "
                      "of each word) against 'sim' parsing; Hefesto's error for 1x is its own.", [numbers],
                      ["sim testbench new cmd03", "sim dut none input/numbers.cir", "hv_run numbers",
                       *(f"sim analysis clear; if {{[catch {{sim analysis add tran {w} 1n}} r]}} {{hv_put n{i} $r}} "
                         f"else {{hv_put n{i} [lindex [lindex [sim analysis list] 0] 1]}}"
                         for i, (w, _) in enumerate(NUMBERS))], WHOLE, outputs=[VALUES, MESSAGES, EXITS]))
    corners = ["tt", "ss", "xx"]
    out.append(Case(
        "SIM-CMD-04", CMD, ["Headless and batch use"],
        "Headless corner sweep script (tt, ss), and the same with a failing corner (xx, no such section): the "
        "reference exit status of each corner deck and the files written.",
        [sky130_tran_deck(f"inv_{c}", c) for c in corners], [ng(f"inv_{c}", f"inv_{c}", "sky130") for c in corners],
        [raw_out("inv_tt.raw"), raw_out("inv_ss.raw"), MESSAGES, EXITS],
        ["sim testbench new cmd04", "sim pdk sky130A", "sim dut none input/inv_tt.cir",
         "catch {sim corner sweep tt,ss,xx -temp 27} r; puts $r", "catch {sim run -all -wait} r; puts $r"],
        pdks=["sky130"], reason=PDKSET))
    out.append(single("SIM-CMD-05", CMD, ["Testbench persistence"],
                      "sim bind A in; sim bind A clk; undo: the 'sim bind A' result and testbench.json are Hefesto's; "
                      "the reference anchors the DIV job of the testbench.", [div_deck()],
                      ["sim testbench new cmd05", "sim dut none input/div.cir", "sim bind A in", "sim bind A clk",
                       "undo", "puts [sim bind A]"], SPECFIXED))
    stages = ["X{i} n{i} n{j} vdd 0 inv".format(i=i, j=i + 1) for i in range(5)]
    chain = (f"{SKY130_LIB.format(corner='tt')}\n.subckt inv A Y VPWR VGND\n"
             "X1 Y A VGND VGND sky130_fd_pr__nfet_01v8 w=0.65 l=0.15\n"
             "X2 Y A VPWR VPWR sky130_fd_pr__pfet_01v8_hvt w=1 l=0.15\nC1 Y VGND 2f\n.ends\n"
             "Vdd vdd 0 1.8\nVin n0 0 pulse(0 1.8 1n 100p 100p 5n 10n)\n" + "\n".join(stages) + "\n.tran 10p 20n")
    out.append(Case(
        "SIM-XP-01", ENG, ["Cross-platform result consistency"],
        "sky130A inverter chain (5 stages, c-mode style capacitors) transient: the reference vectors; the "
        "per-platform deviation statistics against Linux x86_64 (Q-SIM-10) are computed from each platform's replay.",
        [Deck("chain", chain, ["tran1"])], [ng("chain", "chain", "sky130")], [raw_out("chain.raw"), EXITS],
        hef_raw("xp01", "chain", extra=["sim pdk sky130A"]), pdks=["sky130"], reason=PDKSET))
    return out


# --- assembly -------------------------------------------------------------------------------------------

M14_REASON = "needs the iPadOS in-process engine (M14)"
# Whole cases of design D19 whose compared files only the iPadOS engine can give. SIM-ENG-09, SIM-ENG-10 and
# SIM-RES-07 are iPadOS cases too, but their compared files (the reference vectors) match on the desktop engine
# leg since M9 R11, so they replay there; their iPadOS halves stay with the unit tests and M14.
M14_CASES = ("SIM-ENG-07", "SIM-ENG-12")
M14_LEGS = {"SIM-ENG-01": "ipados-values.csv", "SIM-ENG-13": "ipados-inv.raw"}     # iPadOS legs (design D19)

# M9 R11: the outputs still differing on the engine-enabled leg (ci.yml engine-boundary-release) and why; every
# other SIM case replays there with nothing deferred. Outputs that differ by an approved row are listed in DECIDED
# (rows R11-SIM-4, -5, -7 of docs/decisions/m9-decision-table.md), and their entries name the row.
VALIDATION = ("Hefesto refuses the deck before the engine runs (its own coded diagnostic, checked by the unit tests), "
              "so the reference's ngspice messages for that deck have no Hefesto counterpart: row R11-SIM-5")
BATCH = ("ngspice's batch mode (ngspice -b) prints lines the embedded library does not (`Error: incomplete or empty "
         "netlist` after a failed run, the exit status of a run without a circuit): row R11-SIM-7")
LEFT: dict[str, tuple[list[str], str]] = {
    "SIM-CMD-04": (["messages.txt"], "corner xx: " + VALIDATION + " (SIM-RUNSET-007 unknown corner)"),
    "SIM-ENG-02": (["messages.txt", "exit.csv"],
                   "the ps rows are the reference's run that reads the stray .spiceinit (ngbehavior=ps); Hefesto "
                   "never reads it (\"Deterministic engine initialisation\"), so its side has no such run: row "
                   "R11-SIM-4"),
    "SIM-ENG-06": (["messages.txt"], "the unbalanced .subckt: " + VALIDATION + " (SIM-DECK-006)"),
    "SIM-NET-08": (["messages.txt"], "$MYLIB: " + VALIDATION + " (SIM-DECK-023)"),
    "SIM-NET-11": (["exit.csv"], "the deck without an analysis (noan, exit 0 in ngspice): " + VALIDATION +
                   " (SIM-DECK-008, \"Raw decks\")"),
    "SIM-RES-02": (["messages.txt"], BATCH),
    "SIM-RES-03": (["messages.txt"], BATCH + " (the job's failed state matches since the M9 R11 integration)"),
    "SIM-RES-09": (["exit.csv"], "the reference's `load` run: " + BATCH),
    "SIM-RES-11": (["trunc.raw", "values.csv", "messages.txt", "exit.csv"],
                   "the reference's `load` run is reference-side: its plot names are numbered across ngspice's "
                   "session (tran1, tran2, ac3, ...), where a Hefesto import names its plots per job, and its "
                   "`bad rawfile` and batch-mode lines have no Hefesto counterpart; trunc.raw is the first 3000 "
                   "bytes of ngspice's own write, whose `Command:` line Hefesto does not copy (Q-SIM-17), so the "
                   "truncation point differs (Hefesto truncates its own export and refuses it on import): row "
                   "R13-SIM-4; the multi run's "
                   "`Error: no data saved for Transient analysis; analysis not run` and exit status 1 come from "
                   "ngspice's batch mode after the control block's `op` and `tran` (the embedded library runs both "
                   "and prints no such line): " + BATCH),
    "SIM-RUN-03": (["exit.csv"], "the reference's exit status 1 after the control block's `op` and `tran` (`Error: "
                   "no data saved for Transient analysis; analysis not run`, printed by ngspice's batch mode; the "
                   "embedded library runs both and prints no such line): " + BATCH),
}
# Outputs that differ by an approved decision row: case -> (rows, decided outputs). The other outputs of the
# case's LEFT entry stay deferred to M9.
DECIDED: dict[str, tuple[tuple[str, ...], tuple[str, ...]]] = {
    "SIM-CMD-04": (("R11-SIM-5",), ("messages.txt",)),
    "SIM-ENG-02": (("R11-SIM-4",), ("messages.txt", "exit.csv")),
    "SIM-ENG-06": (("R11-SIM-5",), ("messages.txt",)),
    "SIM-NET-08": (("R11-SIM-5",), ("messages.txt",)),
    "SIM-NET-11": (("R11-SIM-5",), ("exit.csv",)),
    "SIM-RES-02": (("R11-SIM-7",), ("messages.txt",)),
    "SIM-RES-03": (("R11-SIM-7",), ("messages.txt",)),
    "SIM-RES-09": (("R11-SIM-7",), ("exit.csv",)),
    "SIM-RES-11": (("R11-SIM-7", "R13-SIM-4"), ("trunc.raw", "values.csv", "messages.txt", "exit.csv")),
    "SIM-RUN-03": (("R11-SIM-7",), ("exit.csv",)),
}
# M9 R15 (row R15-SIM-3): SIM-NET-04's DUT text and op run differ by design: Hefesto renames `a` to `a__c1`
# ("Case-collision handling", Q-SIM-6) where Magic's text keeps both names and the reference ngspice merges them.
COLLISION = ("Hefesto renames the case collision (`a` becomes `a__c1`, its cards written on one line: "
             "simulation-netlist-preparation \"Case-collision handling\", Q-SIM-6) where Magic's ext2spice keeps `A` "
             "and `a` and the reference ngspice merges them into one node, so the DUT text and the op run's vectors "
             "differ by design: row R15-SIM-3")
# M9 R14: SIM-NET-02's three DUT texts replay (hv_dut); magic.txt is Magic's session (row R14-SIM-4).
MAGIC_SESSION = ("magic.txt is the reference's Magic session that wrote the DUT texts (its console, the files it wrote and "
                 "the node lines of its .ext files); Hefesto's layout DUT is extracted in memory by `sim`, and its "
                 "DUT text is compared directly: row R14-SIM-4")
LEFT["SIM-NET-02"] = (["magic.txt"], MAGIC_SESSION)
DECIDED["SIM-NET-02"] = (("R14-SIM-4",), ("magic.txt",))
# M9 R15 (row R15-SIM-1): SIM-NET-12's DUT texts before and after the edit replay as SIM-NET-01's do.
LEFT["SIM-NET-12"] = (["magic.txt"], MAGIC_SESSION)
DECIDED["SIM-NET-12"] = (("R14-SIM-4", "R15-SIM-1"), ("magic.txt",))
LEFT["SIM-NET-04"] = (["inv.spice", "magic.txt", "op.raw"], COLLISION + "; " + MAGIC_SESSION)
DECIDED["SIM-NET-04"] = (("R14-SIM-4", "R15-SIM-3"), ("inv.spice", "magic.txt", "op.raw"))
# M9 R15: the layout DUT cases' testbench runs replay since their references are Hefesto's composed decks
# (golden-capture run 51965832702); magic.txt stays decided (R14-SIM-4). SIM-UI-04's sky130 run replays since `sim
# export` writes a vector shorter than its plot padded with zeros, as ngspice's write does: the BSIM4 device currents
# [is], [ig] and [ib] that savecurrents saves keep no points in ngspice's plot either (BSIM4 has no such parameter).
for _id in ("SIM-NET-01", "SIM-NET-03", "SIM-RES-06", "SIM-UI-04", "SIM-UI-05", "SIM-UI-06"):
    LEFT[_id] = (["magic.txt"], MAGIC_SESSION)
    DECIDED[_id] = (("R14-SIM-4",), ("magic.txt",))


PDK_NAMES = {"sky130": "sky130A", "gf180": "gf180mcuD", "ihp": "sg13g2"}
RUN_LINE = re.compile(r"^ng (\S+) (\S+)(?: (.*))?$")


def pdk_of(init: str) -> str:
    """The PDK of a run.sh ``ng`` line's init arguments (PDK_INIT), or ""."""
    for pdk in ("ihp", "gf180", "sky130"):  # ihp's first line is sky130's: its osdi lines tell them apart
        if init and all(f"'{line}'" in init for line in PDK_INIT[pdk]):
            return pdk
    return ""


def compared_runs(case: Case) -> list[str]:
    """The Hefesto side of the files run.sh writes: each ``ng <label> <deck>`` run of a case deck, in order, as a
    raw-deck job of testbench ``ref`` with the run's PDK (M9 R11). Runs of files that are not case decks (the
    ``load`` runs of SIM-RES-09/-11) are left to the case."""
    decks = {d.name: d for d in case.decks}
    lines = ["# the compared files (values.csv, exit.csv, messages.txt, raw files): the reference runs"]
    current = None
    benches = 0
    for run in case.run:
        m = RUN_LINE.match(run)
        if m is None or m[2] not in decks:
            continue
        pdk = pdk_of(m[3] or "")
        if pdk != current or benches == 0:
            # A new engine for each PDK: a deck's `.option scale` stays in the engine for the next one (open item
            # of M9 R11 for the engine adapter: a gf180 deck after a sky130 one fails to find its model bins).
            lines += [*(["sim engine reset"] if benches else []), f"sim testbench new ref{benches + 1}",
                      *([f"sim pdk {PDK_NAMES[pdk]}"] if pdk else [])]
            benches += 1
            current = pdk
        corner = deck_corner(decks[m[2]])
        run = hef_run(decks[m[2]], m[1])
        if corner:  # a corner the descriptor does not define fails as its reference run does
            run = [f"if {{[catch {{sim corner {corner}}}]}} {{hv_exit {m[1]} 1}} else {{", *run, "}"]
        lines += run
    return lines


# M9 R14: layout DUT cases whose Hefesto side also writes the DUT text of its first `sim dut layout` (cell, file).
DUT_TEXT = {"SIM-NET-03": ("buf", "buf.spice"), "SIM-RES-06": ("buf", "buf.spice"), "SIM-UI-04": ("buf", "buf.spice"),
            "SIM-UI-05": ("inv", "inv.spice"), "SIM-UI-06": ("inv", "inv-rc.spice")}


def with_dut_text(case: Case) -> None:
    """Loads the tech and the cell from input/ first and writes the DUT text right after the first `sim dut layout`."""
    cell, target = DUT_TEXT[case.id]
    at = next(i for i, line in enumerate(case.hefesto) if line.startswith("sim dut layout "))
    deck = f"out/dut-{target}"
    case.hefesto = [*LAYOUT_SETUP.format(cell=cell).splitlines(), *HV_DUT.splitlines(), *case.hefesto[:at + 1],
                    f"sim deck write {deck}", f"hv_dut {deck} out/{target}", *case.hefesto[at + 1:]]


def all_cases() -> list[Case]:
    cases = eng_cases() + net_cases() + res_cases() + ui_cases() + cmd_cases()
    for case in cases:
        if not any("hv_" in line for line in case.hefesto):
            case.hefesto = [*case.hefesto, *compared_runs(case)]
        if case.id in DUT_TEXT:
            with_dut_text(case)
    return sorted(cases, key=lambda c: c.id)


def provenance(case: Case) -> list[str]:
    return ["hefesto", *(PDK_PROVENANCE[p] for p in case.pdks)]


def _q(text: str) -> str:
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def _qlist(items) -> str:
    return "[" + ", ".join(_q(i) for i in items) + "]"


def case_toml(case: Case, engine: bool = True) -> str:
    lines = [HEADER.rstrip("\n"), "#", f"# {case.id} (SIM/CASES.md). Inputs only: expected/ is written by capture.py in CI",
             f"# (golden-capture.yml). Generated by {DRIVER}.", "", "schema = 1", f"id = {_q(case.id)}",
             'area = "SIM"', f"capability = {_q(case.capability)}", f"requirements = {_qlist(case.requirements)}",
             'tool = "ngspice"', f"description = {_q(case.description)}", f"provenance = {_qlist(provenance(case))}",
             "", "[reference]", 'argv = ["sh", "/work/input/run.sh"]', "allow_nonzero_exit = true",
             f"timeout_s = {case.timeout_s}"]
    if case.pdks:  # M9 R11: the replay's PDK store finds the staged sets (<root>/<variant>, "Model library resolution")
        lines += ["", "[env]", 'PDK_ROOT = "{work}/input/pdk"']
    lines += ["", "[hefesto]", 'args = ["--no-log", "{input}/hefesto.tcl"]', 'requires_commands = ["sim"]',
              *(["requires_engine = true"] if engine else [])]
    for ext in (e for pdk in case.pdks for e in PDK_EXTERNAL[pdk]):
        lines += ["", "[[external]]", *(f"{k} = {_q(v)}" for k, v in ext.items())]
    for name, source, comparator, masks in case.outputs:
        lines += ["", "[[outputs]]", f"name = {_q(name)}", f"source = {_q(source)}", f"comparator = {_q(comparator)}",
                  f"masks = {_qlist(masks)}"]
    return "\n".join(lines) + "\n"


# The Hefesto side's writers of the files run.sh writes (M9 R11): values.csv (name,value rows), exit.csv
# (<label>,<exit status>: 0 when the run's job completed, else 1) and messages.txt (the engine's lines of the
# run's job log that run.sh's grep keeps, prefixed with the label, the work folder written as <work>/).
HV_PROLOGUE = r"""file mkdir out
# Each file is opened on its first row (a script may write one itself); hv_close creates the ones nobody wrote.
array set hv_files {values out/values.csv exits out/exit.csv messages out/messages.txt}
proc hv_channel {kind} {
  if {![info exists ::hv_$kind]} {
    set ::hv_$kind [open $::hv_files($kind) w]
    if {$kind eq "values"} { puts $::hv_values name,value }
  }
  return [set ::hv_$kind]
}
proc hv_put {name value} { puts [hv_channel values] "$name,$value" }
proc hv_exit {label code} { puts [hv_channel exits] "$label,$code" }
# hv_plot <job>: the job's last plot, the one ngspice's run leaves current (where an echoed expression is evaluated)
proc hv_plot {job} { lindex [sim plots $job] end }
proc hv_vec {job vec {mode mag}} { sim vector $job [hv_plot $job] $vec -mode $mode }
proc hv_at {job vec index {mode mag}} { lindex [hv_vec $job $vec $mode] $index }
proc hv_last {job vec} { lindex [hv_vec $job $vec] end }
# hv_levels <run set>: each point's level text, the fourth column of the run set's stored points.csv
proc hv_levels {rs} {
  set f [open [lindex [glob simulations/*/$rs/points.csv] 0]]
  set rows [lrange [split [string trim [read $f]] \n] 1 end]
  close $f
  lmap row $rows { lindex [split $row ,] 3 }
}
proc hv_log {label job} {
  if {$job eq "" || [catch {open sim/$job/log.txt} f]} { return }
  set work "[pwd]/"
  foreach line [split [read $f] \n] {
    if {![regexp {^[OE] (?:stdout |stderr )?(.*)$} $line -> text]} { continue }
    # the engine's answer to Hefesto's own preload of a descriptor OSDI module it was built without (R11-SIM-8)
    if {[regexp {^Error: (OSDI model '[^']*' is not built into this app|Library \S+\.osdi couldn't be loaded!)$} $text]
        || $text eq "Warning: OSDI libs have not been loaded successfully."} {
      continue
    }
    if {[regexp {^ *(Error|ERROR|error|Warning|warning)|[Tt]imestep too small|[Cc]ould not find|[Uu]nknown} $text]} {
      puts [hv_channel messages] "$label: [string map [list $work <work>/] $text]"
    }
  }
  close $f
}
# hv_run <label> ?<sim run option>...?: one run of the current testbench (exit.csv, messages.txt); the job id,
# empty when the deck was refused before a job started.
proc hv_run {label args} {
  set before [llength [sim jobs]]
  set code [catch {sim run -wait {*}$args}]
  set job [expr {[llength [sim jobs]] > $before ? [lindex [sim jobs] 0] : ""}]
  hv_exit $label [expr {$code ? 1 : 0}]
  hv_log $label $job
  return $job
}
proc hv_close {} {
  foreach kind {values exits messages} {
    if {[info exists ::hv_$kind] || ![file exists $::hv_files($kind)]} { close [hv_channel $kind] }
  }
}
"""


def hefesto_tcl(case: Case) -> str:
    return (f"# {case.id}: the Hefesto side ({DRIVER}); writes the compared files under out/.\n"
            + HV_PROLOGUE + "\n".join(case.hefesto) + "\nhv_close\n")


def files_of(case: Case) -> dict[str, str]:
    out = {"case.toml": case_toml(case), "input/run.sh": run_script(case), "input/hefesto.tcl": hefesto_tcl(case)}
    for deck in case.decks:
        out[f"input/{deck.name}.cir"] = hefesto_deck(case.id, deck)
        out[f"input/ref/{deck.name}.cir"] = reference_deck(case.id, deck)
    for name, body in case.files.items():
        out[f"input/{name}"] = body
    return out


def write(cases: list[Case], check: bool = False, root: Path = CASES) -> list[str]:
    """Writes the cases (with ``check``, lists the files that differ). input/ files not written are removed."""
    stale = []
    for case in cases:
        directory = root / case.id
        wanted = files_of(case)
        for rel, body in wanted.items():
            path = directory / rel
            if path.is_file() and path.read_text(encoding="utf-8") == body:
                continue
            stale.append(str(path))
            if not check:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(body, encoding="utf-8", newline="")
        for path in sorted((directory / "input").rglob("*")) if (directory / "input").is_dir() else []:
            if path.is_file() and str(path.relative_to(directory)) not in wanted:
                stale.append(str(path))
                if not check:
                    path.unlink()
    return stale


DEFERRAL_BEGIN = "# --- SIM deferrals (m9-lvs-simulation task 3.6; tools/golden/authoring/sim_cases.py) ---\n"
DEFERRAL_END = "# --- END SIM deferrals ---\n"
IPAD_REASONS = {"iPadOS only"}


def _deferral_entry(case: Case) -> str:
    """The deviations.toml entry of ``case``, or "" when it replays with nothing deferred (M9 R11)."""
    names = [o[0] for o in case.outputs]
    if case.id in M14_CASES:
        return f"\n[{case.id}]\ndeferred = \"M14\"\noutputs = {_qlist(names)}\nreason = {_q(M14_REASON)}\n"
    leg = M14_LEGS.get(case.id)
    left = LEFT.get(case.id)
    if left is None and leg is None:
        return ""
    outputs, reason = left if left is not None else ([], "")
    outputs = list(outputs) or ([n for n in names if n != leg] if left is not None else [])
    if leg and not outputs:
        reason = f"{leg} is the iPadOS leg of design D19: {M14_REASON}"
        return f"\n[{case.id}]\ndeferred = \"M14\"\noutputs = {_qlist([leg])}\nreason = {_q(reason)}\n"
    if leg:
        reason += f"; {leg} is the iPadOS leg of design D19: {M14_REASON}"
        return (f"\n[{case.id}]\ndeferred = \"M9\"\ndeferred_outputs = {{ {_q(leg)} = \"M14\" }}\n"
                f"outputs = {_qlist([*outputs, leg])}\nreason = {_q(reason)}\n")
    if case.id in DECIDED:
        return _decided_entry(case.id, outputs, reason)
    return f"\n[{case.id}]\ndeferred = \"M9\"\noutputs = {_qlist(outputs)}\nreason = {_q(reason)}\n"


def _decided_entry(case_id: str, outputs: list[str], reason: str) -> str:
    """The entry of a case whose outputs differ by an approved row (DECIDED); its other outputs stay deferred."""
    rows, decided = DECIDED[case_id]
    head = f"\n[{case_id}]\ndecisions = {_qlist(list(rows))}\n"
    later = [n for n in outputs if n not in decided]
    if later:
        head += "deferred = \"M9\"\ndeferred_outputs = { " + ", ".join(f'{_q(n)} = "M9"' for n in later) + " }\n"
    return head + f"outputs = {_qlist(outputs)}\nreason = {_q(reason)}\n"


def deferral_block(cases: list[Case]) -> str:
    return DEFERRAL_BEGIN + "".join(_deferral_entry(c) for c in cases) + "\n" + DEFERRAL_END


def write_deferrals(cases: list[Case], check: bool = False, path: Path = DEVIATIONS) -> bool:
    text = path.read_text(encoding="utf-8")
    block = deferral_block(cases)
    if DEFERRAL_BEGIN in text:
        start = text.index(DEFERRAL_BEGIN)
        end = text.index(DEFERRAL_END, start) + len(DEFERRAL_END)
        new = text[:start] + block + text[end:]
    else:
        new = text.rstrip("\n") + "\n\n" + block
    if new != text and not check:
        path.write_text(new, encoding="utf-8")
    return new != text


def m14_deferred(cases: list[Case]) -> list[str]:
    """The cases and legs deferred to M14, as ``<case>`` or ``<case>:<output>``."""
    return sorted([c.id for c in cases if c.id in M14_CASES] +
                  [f"{c.id}:{M14_LEGS[c.id]}" for c in cases if c.id in M14_LEGS])


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="report stale files, write nothing")
    parser.add_argument("--list", action="store_true", help="print the case ids")
    parser.add_argument("--deferred", action="store_true", help="print the cases and legs deferred to M14")
    parser.add_argument("--dispatch", action="store_true", help="print the golden-capture.yml dispatch command")
    args = parser.parse_args(argv)
    cases = all_cases()
    if args.list or args.deferred or args.dispatch:
        if args.list:
            print("\n".join(c.id for c in cases))
        if args.deferred:
            print("\n".join(m14_deferred(cases)))
        if args.dispatch:
            dirs = " ".join(f"tests/golden/SIM/cases/{c.id}" for c in cases)
            print(f'gh workflow run golden-capture.yml --ref <branch> -f mode=capture -f cases="{dirs}"')
        return 0
    changed = write_deferrals(cases, check=args.check)
    stale = write(cases, check=args.check)
    for path in ([str(DEVIATIONS)] if changed else []) + stale:
        print(path)
    return 1 if (args.check and (stale or changed)) else 0


if __name__ == "__main__":
    sys.exit(main())

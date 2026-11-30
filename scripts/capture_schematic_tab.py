#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Captures of the desktop Schematic tab for docs/design/m8-ui-conformance.md.

openspec/changes/m8-schematic task 13.2. Runs the product app (`hefesto`) once
per conformance row, each time with `--run` commands and an `--input` script,
and keeps a PPM capture and the app's output per run:

  tab        the Schematic tab of the test bench (Linux: a click on the view
             tab segment; macOS, whose 1024 px screen hides the view tabs:
             `tab schematic`); gating, as since round 6/7;
  selection  a netlist run (writes the wires' `lab`), `hilight net IN`,
             `hilight instance C1`, `select wire 0`, `select instance R1` (the panel
             shows the object selected last): the selection mark, R1's properties in the
             field view and the net highlighting; gating;
  field      a click on the `value` row of R1 (place printed by the
             selection run), the value typed in the field editor, Return:
             one `schematic setprop` line; reported;
  pan        a middle-drag and a pinch on the canvas: pan and zoom; reported;
  netlist    the `n` binding on a schematic whose resistor value takes 4 s of
             Tcl: the capture is taken in the frame the Interrupt card first
             shows (--capture-running); the fit holds the whole value text
             (round 9); reported;
  descend-keys  the same two-level schematic, a click on x1 at the middle of
             the canvas and the `e` binding: click selection, key focus and
             the descend key (round 9); reported;
  hierarchy  a two-level schematic and `schematic descend x1`: the breadcrumb
             "top.sch › x1" (round 9); reported;
  messages   a schematic with a missing symbol and a failing `schematic select
             instance NOPE`: the messages panel with an error (round 9);
             reported;
  waveforms  Linux only (the 1024 px macOS screen hides the view tabs): the
             pointer resting on the disabled Waveforms segment, so the view
             tabs' tooltip naming M9 shows (round 9); reported;
  topbar     Linux only: the Schematic tab at 1920 x 1000, where the top bar
             has room for its Netlist button (round 9); reported;
  keys       the key-binding sheet opened on the Schematic tab: the
             `schematic` table, its list not collapsed (round 9: the sheet
             lies over the window); reported;
  keys-layout the same sheet on the Layout view (its tool's table); reported.

M8 round 10 (reported, not gating):

  wire-pick  a click on the middle of the test bench's wire 0 (place printed
             by the tab run): `schematic select wire 0`, the wire's
             properties in the field view;
  drag-place a drag from the first library row onto the canvas: one more
             instance, placed by `schematic place` where it was dropped;
  ascend     the two-level schematic after `schematic descend x1`, the
             Ctrl+E binding: back to the top (depth 0);
  crumb      the same, then a click on the breadcrumb's first crumb: back to
             the top (depth 0);
  default-keys a click on x1, then R, F, u, U and k on the canvas (rotate and
             flip about the pointer, undo, redo, highlight) and q (x1 in the
             properties panel);
  clipboard  a click on x1, Copy (Ctrl-C; Command-C on macOS), the pointer
             moved over the canvas, Paste (Ctrl-V; Command-V): one more
             instance, pasted at the pointer.

After each `--input` script the app prints "hefesto: schematic tab ..." and
"hefesto: schematic state ..." (SchematicView::status_line and state_line).
The gating runs fail the step; the others print a warning and are recorded
in summary.txt for the conformance review.

usage: capture_schematic_tab.py --app build/<preset>/src/shell/desktop/hefesto --leg <name> --out schematic-captures
"""

from __future__ import annotations

import argparse
import os
import platform
import re
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

TESTBENCH = "tests/data/schem/devlib/tb/ihp_style_tb.sch"
RC_FILE = "tests/data/schem/devlib/tb/xschemrc"
TAB_LINE = re.compile(r"^hefesto: schematic tab (?P<crumb>\S+), (?P<n>\d+) instances, (?P<pending>\d+) pending, "
                      r"canvas (?P<w>\d+) x (?P<h>\d+)$", re.M)
STATE_LINE = re.compile(r"^hefesto: schematic state (?P<state>.*)$", re.M)
CANVAS_AT = re.compile(r"canvas at (?P<x>-?\d+),(?P<y>-?\d+)")
ROWS_AT = re.compile(r"rows at (?P<x>-?\d+),(?P<y>-?\d+)")
ZOOM = re.compile(r"zoom (?P<z>[0-9.e+-]+) (?P<mode>user view|fitted)")
KEY_SHEET = re.compile(r"^hefesto: key sheet (?P<table>\S+), list (?P<w>\d+) x (?P<h>\d+)$", re.M)
MESSAGES = re.compile(r"messages (?P<errors>\d+) errors (?P<warnings>\d+) warnings")
WIRE0_AT = re.compile(r"wire0 at (?P<x>-?\d+),(?P<y>-?\d+)")
LIBRARY_AT = re.compile(r"library at (?P<x>-?\d+),(?P<y>-?\d+)")
COMMANDS = re.compile(r"commands (?P<n>\d+) last (?P<last>[^,\s]+)")
CRUMB_BAR = 28  # schematic_view.cpp kCrumbBar: the breadcrumb bar right above the canvas
ROW_HEIGHT = 24  # schematic_view.cpp kRowHeight
WAVEFORMS_AT = "505,24"  # the Waveforms segment of the view tabs at 1280 x 800 (tabs at x 252-548)
MIN_KEY_LIST = 100  # px: the round-8 macOS sheet's list was 0 px tall
PARK = "move 26,700"  # the pointer rests on the empty foot of the tool rail: no canvas tooltip in the capture

# A resistor whose value takes 4 s of Tcl when netlisted, so the netlist run
# lasts past kLongRunning (2 s) and the netlist bar shows the Interrupt card.
# The value holds no brace: an unescaped `}` ends the property string
# (schematic-file-format "Brace strings"), which cut the round-8 busy loop
# short (CI run 46157889301: "netlist done in 8 ms, no card"). Tcl's `after`
# sleeps under the run's progress hook, so the bar repaints meanwhile.
SLOW_SCHEMATIC = """v {xschem version=3.4.8RC file_version=1.3
* SPDX-License-Identifier: Apache-2.0
* Copyright 2026 The Hefesto Authors
}
G {}
K {}
V {}
S {}
F {}
E {}
N 0 -60 0 -30 {}
N 0 30 0 60 {}
C {devices/res.sym} 0 0 0 0 {name=R1
value="tcleval([after 4000]10k)"
m=1}
C {devices/gnd.sym} 0 60 0 0 {name=l1 lab=GND}
C {lab_pin.sym} 0 -60 0 0 {name=p1 sig_type=std_logic lab=A}
"""

HEADER = """v {xschem version=3.4.8RC file_version=1.3
* SPDX-License-Identifier: Apache-2.0
* Copyright 2026 The Hefesto Authors
}
G {}
K {}
V {}
S {}
F {}
E {}
"""

# A two-level hierarchy for the breadcrumb: top.sch places x1 of inv.sym, a
# subcircuit whose schematic inv.sch holds a resistor between its ports.
INV_SYMBOL = """v {xschem version=3.4.8RC file_version=1.3
* SPDX-License-Identifier: Apache-2.0
* Copyright 2026 The Hefesto Authors
}
G {}
K {type=subcircuit
format="@name @pinlist @symname"
template="name=x1"}
V {}
S {}
E {}
L 4 -40 0 -20 0 {}
L 4 20 0 40 0 {}
B 4 -20 -20 20 20 {}
B 5 -42.5 -2.5 -37.5 2.5 {name=A dir=in}
B 5 37.5 -2.5 42.5 2.5 {name=Y dir=out}
T {@name} -20 -40 0 0 0.3 0.3 {}
T {@symname} -20 24 0 0 0.3 0.3 {}
"""
INV_SCHEMATIC = HEADER + """N -120 0 -30 0 {lab=A}
N 30 0 120 0 {lab=Y}
C {ipin.sym} -120 0 0 0 {name=p1 lab=A}
C {opin.sym} 120 0 0 0 {name=p2 lab=Y}
C {res.sym} 0 0 1 0 {name=R1
value=1k
m=1}
"""
TOP_SCHEMATIC = HEADER + """N -140 0 -40 0 {lab=IN}
N 40 0 140 0 {lab=OUT}
C {inv.sym} 0 0 0 0 {name=x1}
C {lab_pin.sym} -140 0 0 0 {name=p1 lab=IN}
C {lab_pin.sym} 140 0 0 1 {name=p2 lab=OUT}
"""

# A schematic with a symbol no library holds: its placeholder and the
# resolver's warning in the messages panel.
MISSING_SCHEMATIC = HEADER + """N 0 -60 0 -30 {}
C {devices/res.sym} 0 0 0 0 {name=R1
value=1k
m=1}
C {no_such_part.sym} 160 0 0 0 {name=X9}
"""


@dataclass
class Run:
    name: str
    output: str = ""
    ok: bool = True
    notes: list[str] = field(default_factory=list)

    def state(self) -> str:
        m = STATE_LINE.search(self.output)
        return m.group("state") if m else ""

    def check(self, condition: bool, what: str) -> None:
        self.notes.append(("ok: " if condition else "FAILED: ") + what)
        self.ok = self.ok and condition


class App:
    def __init__(self, app: str, leg: str, out: Path) -> None:
        self.app = app
        self.leg = leg
        self.out = out
        self.linux = platform.system() == "Linux"

    def run(self, name: str, commands: str, steps: str, extra: list[str] | None = None) -> Run:
        capture = self.out / f"schematic-{name}-{self.leg}.ppm"
        if name == "tab":  # the round-6 artifact name, kept for the earlier conformance records
            capture = self.out / f"schematic-tab-{self.leg}.ppm"
        args = [self.app, "--width", "1280", "--height", "800", "--input", steps,
                "--capture", str(capture), "--no-vsync"]
        if commands:
            args[1:1] = ["--run", commands]
        args += extra if extra is not None else ["--capture-frames", "60"]
        env = dict(os.environ)
        if self.linux:
            env["RAVEN_WINDOW_SYSTEM"] = "x11"
            args = ["xvfb-run", "-a", "-s", "-screen 0 1920x1080x24", *args]
        print(f"== {name}: {' '.join(args)}", flush=True)
        done = subprocess.run(args, env=env, capture_output=True, text=True, timeout=300, check=False)
        run = Run(name, done.stdout + done.stderr)
        (self.out / f"schematic-{name}-{self.leg}.log").write_text(run.output)
        print(run.output, flush=True)
        run.check(done.returncode == 0, f"exit status {done.returncode}")
        run.check(capture.is_file() and capture.stat().st_size > 0, f"capture {capture.name}")
        return run


def point(pattern: re.Pattern[str], state: str) -> tuple[int, int] | None:
    m = pattern.search(state)
    return (int(m.group("x")), int(m.group("y"))) if m else None


def tab_run(app: App) -> tuple[Run, tuple[int, int, int, int] | None]:
    opened = f"schematic open {TESTBENCH}"
    if app.linux:  # the Schematic segment of the view tabs at 1280 x 800 (x 320-405)
        run = app.run("tab", opened, "wait 500; down 362,24; up 362,24; wait 3000")
    else:
        run = app.run("tab", f"{opened}; tab schematic", f"{PARK}; wait 500; wait 3000")
    tab = TAB_LINE.search(run.output)
    run.check(tab is not None and tab.group("crumb") == "ihp_style_tb.sch" and int(tab.group("n")) > 0
              and tab.group("pending") == "0", "the Schematic tab shows ihp_style_tb.sch, all symbols resolved")
    run.check("\nhefesto: panel " not in "\n" + run.output, "no layout dock around the Schematic tab")
    width, height = (int(tab.group("w")), int(tab.group("h"))) if tab else (0, 0)
    run.check(width >= 400 and height >= 250, f"canvas {width} x {height} px (at least 400 x 250)")
    origin = point(CANVAS_AT, run.state())
    return run, (origin[0], origin[1], width, height) if origin else None


def selection_run(app: App) -> Run:
    commands = (f"schematic open {TESTBENCH}; tab schematic; schematic netlist; schematic hilight net IN; "
                "schematic hilight instance C1; schematic select wire 0; schematic select instance R1")
    run = app.run("selection", commands, f"{PARK}; wait 500; wait 2000")
    state = run.state()
    run.check("properties R1 3 rows name=R1 value=10k m=1" in state, "the field view shows R1's three attributes")
    run.check("selected 1 instances 1 wires" in state, "R1 and wire 0 carry the selection mark")
    lit = re.search(r"highlights (\d+) nets (\d+) instances", state)
    run.check(lit is not None and int(lit.group(1)) >= 1 and int(lit.group(2)) >= 1,
              "net IN and instance C1 highlighted")
    return run


def field_run(app: App, rows: tuple[int, int]) -> Run:
    x, y = rows[0] + 40, rows[1] + ROW_HEIGHT + ROW_HEIGHT // 2  # the second row: value
    commands = f"schematic open {TESTBENCH}; tab schematic; schematic select instance R1"
    steps = (f"wait 800; down {x},{y}; up {x},{y}; wait 300; key end; key backspace; key backspace; "
             "key backspace; text 47k; key return; wait 1500")
    run = app.run("field", commands, steps)
    run.check("value=47k" in run.state(), "the field editor ran schematic setprop instance R1 value 47k")
    return run


def pan_run(app: App, canvas: tuple[int, int, int, int], fitted_zoom: str) -> Run:
    cx, cy = canvas[0] + canvas[2] // 2, canvas[1] + canvas[3] // 2
    steps = (f"wait 800; down {cx},{cy} middle; move {cx + 40},{cy + 20}; move {cx + 80},{cy + 40}; "
             f"up {cx + 80},{cy + 40} middle; wait 1500")
    run = app.run("pan", f"schematic open {TESTBENCH}; tab schematic", steps,
                  ["--capture-frames", "60", "--pinch", f"{cx},{cy},1.6"])
    zoom = ZOOM.search(run.state())
    run.check(zoom is not None and zoom.group("mode") == "user view", "the view left the fit (user view)")
    run.check(zoom is not None and zoom.group("z") != fitted_zoom, f"zoom changed from the fitted {fitted_zoom}")
    return run


def netlist_run(app: App, canvas: tuple[int, int, int, int]) -> Run:
    work = app.out / "work"
    work.mkdir(parents=True, exist_ok=True)
    (work / "slow_netlist.sch").write_text(SLOW_SCHEMATIC)
    (work / "xschemrc").write_text(Path(RC_FILE).read_text())
    x, y = canvas[0] + 8, canvas[1] + 8  # a click on an empty corner gives the canvas the key focus
    steps = f"wait 800; down {x},{y}; up {x},{y}; wait 200; key n; wait 1000"
    run = app.run("netlist", f"schematic open {work / 'slow_netlist.sch'}; tab schematic", steps,
                  ["--capture-running"])
    state = run.state()
    run.check("netlist done" in state, "the netlist action ran to the end")
    run.check("card seen" in state, "the netlist bar drew the Interrupt card (captured in that frame)")
    return run


def work_dir(app: App, name: str) -> Path:
    """A folder of its own with the test bench's xschemrc, the work folder also on the library path."""
    work = (app.out / "work" / name).resolve()
    work.mkdir(parents=True, exist_ok=True)
    (work / "xschemrc").write_text(Path(RC_FILE).read_text() + f"append XSCHEM_LIBRARY_PATH :{work}\n")
    return work


def hierarchy_run(app: App) -> Run:
    work = work_dir(app, "hierarchy")
    (work / "inv.sym").write_text(INV_SYMBOL)
    (work / "inv.sch").write_text(INV_SCHEMATIC)
    (work / "top.sch").write_text(TOP_SCHEMATIC)
    run = app.run("hierarchy", f"schematic open {work / 'top.sch'}; tab schematic; schematic descend x1",
                  f"{PARK}; wait 500; wait 2000")
    run.check("depth 1" in run.state(), "the breadcrumb shows one level under the top (descend x1)")
    return run


def descend_keys_run(app: App, canvas: tuple[int, int, int, int]) -> Run:
    # A click on x1 (drawn at the middle of the fitted canvas) gives the canvas the key focus and makes
    # x1 the instance last clicked; the `e` binding of the `schematic` table then descends into it.
    work = work_dir(app, "descend-keys")
    (work / "inv.sym").write_text(INV_SYMBOL)
    (work / "inv.sch").write_text(INV_SCHEMATIC)
    (work / "top.sch").write_text(TOP_SCHEMATIC)
    cx, cy = canvas[0] + canvas[2] // 2, canvas[1] + canvas[3] // 2
    steps = f"wait 800; down {cx},{cy}; up {cx},{cy}; wait 300; key e; wait 300; {PARK}; wait 2000"
    run = app.run("descend-keys", f"schematic open {work / 'top.sch'}; tab schematic", steps)
    run.check("depth 1" in run.state(), "a click on x1 and the e binding descend one level")
    return run


def hierarchy_dir(app: App, name: str) -> Path:
    work = work_dir(app, name)
    (work / "inv.sym").write_text(INV_SYMBOL)
    (work / "inv.sch").write_text(INV_SCHEMATIC)
    (work / "top.sch").write_text(TOP_SCHEMATIC)
    return work


def instances(run: Run) -> int:
    tab = TAB_LINE.search(run.output)
    return int(tab.group("n")) if tab else -1


def last_command(run: Run) -> str:
    m = COMMANDS.search(run.state())
    return m.group("last") if m else ""


def wire_pick_run(app: App, wire: tuple[int, int]) -> Run:
    x, y = wire
    run = app.run("wire-pick", f"schematic open {TESTBENCH}; tab schematic",
                  f"wait 800; down {x},{y}; up {x},{y}; wait 300; {PARK}; wait 1500")
    state = run.state()
    run.check("selected 0 instances 1 wires" in state, "a click on wire 0 selects it alone")
    run.check("properties Wire 0" in state, "the properties panel shows wire 0")
    return run


def drag_place_run(app: App, library: tuple[int, int], canvas: tuple[int, int, int, int], before: int) -> Run:
    x0, y0 = library[0] + 40, library[1] + ROW_HEIGHT // 2  # the first symbol row
    cx, cy = canvas[0] + canvas[2] // 3, canvas[1] + canvas[3] // 3
    moves = "; ".join(f"move {x0 + (cx - x0) * k // 6},{y0 + (cy - y0) * k // 6}" for k in range(1, 7))
    steps = f"wait 800; move {x0},{y0}; down {x0},{y0}; {moves}; up {cx},{cy}; wait 300; {PARK}; wait 1500"
    run = app.run("drag-place", f"schematic open {TESTBENCH}; tab schematic", steps)
    run.check(instances(run) == before + 1, f"one more instance ({before} before, {instances(run)} after)")
    run.check(last_command(run) == "place", "placed by schematic place")
    return run


def ascend_run(app: App, canvas: tuple[int, int, int, int]) -> Run:
    work = hierarchy_dir(app, "ascend")
    x, y = canvas[0] + 8, canvas[1] + 8  # an empty corner: the key focus on the canvas
    steps = f"wait 800; down {x},{y}; up {x},{y}; wait 300; key ctrl+e; wait 300; {PARK}; wait 1500"
    run = app.run("ascend", f"schematic open {work / 'top.sch'}; tab schematic; schematic descend x1", steps)
    run.check("depth 0" in run.state(), "Ctrl+E ascends from x1 to the top")
    run.check(last_command(run) == "ascend", "the binding ran schematic ascend")
    return run


def crumb_run(app: App, canvas: tuple[int, int, int, int]) -> Run:
    work = hierarchy_dir(app, "crumb")
    x, y = canvas[0] + 24, canvas[1] - CRUMB_BAR // 2  # inside the first crumb "top.sch"
    steps = f"wait 800; down {x},{y}; up {x},{y}; wait 300; {PARK}; wait 1500"
    run = app.run("crumb", f"schematic open {work / 'top.sch'}; tab schematic; schematic descend x1", steps)
    run.check("depth 0" in run.state(), "a click on the top crumb ascends to it")
    return run


def default_keys_run(app: App, canvas: tuple[int, int, int, int]) -> Run:
    work = hierarchy_dir(app, "default-keys")
    cx, cy = canvas[0] + canvas[2] // 2, canvas[1] + canvas[3] // 2  # x1, as descend-keys
    steps = (f"wait 800; down {cx},{cy}; up {cx},{cy}; wait 300; key shift+r; wait 200; key shift+f; wait 200; "
             f"key u; wait 200; key shift+u; wait 200; key k; wait 200; key q; wait 300; {PARK}; wait 1500")
    run = app.run("default-keys", f"schematic open {work / 'top.sch'}; tab schematic", steps)
    state = run.state()
    run.check(last_command(run) == "hilight", "R, F, u, U and k ran their lines (the last: schematic hilight)")
    run.check("properties x1" in state, "q shows x1 in the properties panel")
    return run


def clipboard_run(app: App, canvas: tuple[int, int, int, int]) -> Run:
    work = hierarchy_dir(app, "clipboard")
    cx, cy = canvas[0] + canvas[2] // 2, canvas[1] + canvas[3] // 2
    chord = "ctrl" if app.linux else "cmd"
    px, py = cx + canvas[2] // 4, cy + canvas[3] // 4
    steps = (f"wait 800; down {cx},{cy}; up {cx},{cy}; wait 300; key {chord}+c; wait 300; move {px},{py}; "
             f"wait 200; key {chord}+v; wait 500; {PARK}; wait 1500")
    run = app.run("clipboard", f"schematic open {work / 'top.sch'}; tab schematic", steps)
    run.check(instances(run) == 4, f"Paste added the copied x1 (4 instances, {instances(run)} shown)")
    run.check(last_command(run) == "paste", "pasted by schematic paste at the pointer")
    run.check("properties x2" in run.state(), "the properties panel follows the pasted x2 (the sole selection)")
    return run


def topbar_run(app: App) -> Run:
    # At 1920 x 1000 the top bar has room for the deferred actions: the Netlist button shows next to
    # Simulate (it gives way at 1280 px, before the view tabs).
    run = app.run("topbar", f"schematic open {TESTBENCH}; tab schematic", f"{PARK}; wait 500; wait 2000",
                  ["--capture-frames", "60", "--width", "1920", "--height", "1000"])
    run.check(TAB_LINE.search(run.output) is not None, "the Schematic tab is shown at 1920 x 1000")
    return run


def messages_run(app: App) -> Run:
    work = work_dir(app, "messages")
    (work / "missing.sch").write_text(MISSING_SCHEMATIC)
    run = app.run("messages", f"schematic open {work / 'missing.sch'}; tab schematic; schematic select instance NOPE",
                  f"{PARK}; wait 500; wait 3000")
    counts = MESSAGES.search(run.state())
    run.check(counts is not None and int(counts.group("errors")) >= 1, "the messages panel lists the failed select")
    return run


def waveforms_run(app: App) -> Run:
    # The pointer comes from outside the view tabs and rests on the disabled Waveforms segment until their
    # tooltip shows. The tab is shown with `tab schematic`, not a click on its segment: a press on the
    # control hides its tooltip until the pointer leaves it (CI run 46219518648 showed no tooltip).
    steps = f"wait 500; {PARK}; wait 500; move {WAVEFORMS_AT}; wait 2500"
    run = app.run("waveforms", f"schematic open {TESTBENCH}; tab schematic", steps)
    run.check(TAB_LINE.search(run.output) is not None, "the Schematic tab is shown under the tooltip")
    return run


def keys_run(app: App, name: str, commands: str, table: str | None) -> Run:
    run = app.run(name, commands, f"{PARK}; wait 500; wait 1500")
    sheet = KEY_SHEET.search(run.output)
    if table is not None:
        run.check(sheet is not None and sheet.group("table") == table, f"the sheet opens on the {table} table")
    height = int(sheet.group("h")) if sheet else 0
    run.check(height >= MIN_KEY_LIST, f"the bindings list is {height} px tall (at least {MIN_KEY_LIST})")
    return run


def canvas_runs(app: App, tab, canvas, fitted) -> list:
    """The runs that need the canvas: pan, netlist, keys, navigation, clipboard and drag-to-place."""
    runs = [pan_run(app, canvas, fitted.group("z") if fitted else "?"),
            netlist_run(app, canvas),
            descend_keys_run(app, canvas),
            # M8 round 10.
            ascend_run(app, canvas),
            crumb_run(app, canvas),
            default_keys_run(app, canvas),
            clipboard_run(app, canvas)]
    library = point(LIBRARY_AT, tab.state())
    if library is not None:
        runs.append(drag_place_run(app, library, canvas, instances(tab)))
    return runs


def reported_runs(app: App, tab, selection, canvas) -> list:
    """The runs after the two gating ones (tab and selection), in the order the summary lists them."""
    runs = []
    rows = point(ROWS_AT, selection.state())
    if rows is not None:
        runs.append(field_run(app, rows))
    if canvas is not None:
        runs += canvas_runs(app, tab, canvas, ZOOM.search(tab.state()))
    wire = point(WIRE0_AT, tab.state())
    if wire is not None:
        runs.append(wire_pick_run(app, wire))
    runs.append(hierarchy_run(app))
    runs.append(messages_run(app))
    if app.linux:
        runs.append(waveforms_run(app))
        runs.append(topbar_run(app))
    runs.append(keys_run(app, "keys", f"schematic open {TESTBENCH}; tab schematic; panel keys show", "schematic"))
    runs.append(keys_run(app, "keys-layout", "panel keys show", None))
    return runs


def summary_lines(runs: list, gating: list, leg: str) -> list[str]:
    """One verdict line per run with its notes and state; a reported run that failed is a CI warning."""
    lines = []
    for run in runs:
        verdict = "ok" if run.ok else ("FAILED" if run in gating else "not reached")
        lines.append(f"{run.name}: {verdict}")
        lines += [f"  {note}" for note in run.notes]
        if run.state():
            lines.append(f"  state: {run.state()}")
        if not run.ok and run not in gating:
            print(f"::warning::Schematic capture '{run.name}' ({leg}): " +
                  "; ".join(n for n in run.notes if n.startswith("FAILED")))
    return lines


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--app", required=True)
    parser.add_argument("--leg", required=True)
    parser.add_argument("--out", required=True, type=Path)
    a = parser.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    app = App(a.app, a.leg, a.out)

    tab, canvas = tab_run(app)
    selection = selection_run(app)
    gating = [tab, selection]
    runs = gating + reported_runs(app, tab, selection, canvas)
    summary = "\n".join(summary_lines(runs, gating, a.leg)) + "\n"
    (a.out / "summary.txt").write_text(summary)
    print(summary)
    return 0 if all(run.ok for run in gating) else 1


if __name__ == "__main__":
    sys.exit(main())

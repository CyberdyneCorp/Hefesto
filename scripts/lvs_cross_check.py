#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Compare the verdicts of Hefesto's LVS with those of a second program, ohmic.

openspec/changes/ohmic-engines, capability lvs-cross-check. Both programs get the
same circuits and answer `match`, `mismatch` or `no verdict`. The comparisons are:

- golden: the first `lvs` call of each case in tests/golden/LVS/cases that compares
  two SPICE or CDL files, when nothing in the case changes the comparison in a way
  that ohmic cannot be told (setup statements, options, earlier commands). The others
  are listed as not comparable, with the reason;
- cell: the Desktop Beta inverter of each PDK as Hefesto extracts it, against its
  schematic netlist. Hefesto reads the PDK's netgen setup file; ohmic knows the
  devices of these processes itself;
- fault: each of these cells with one planted fault.

Differences live in tests/lvs_cross_check/reviewed.toml. The check fails for a
difference without an entry, for an entry whose answers changed or whose comparison
agrees, for a planted fault that Hefesto does not find, and when fewer comparisons
ran than the file records.

Usage:
    lvs_cross_check.py collect --build build/linux-release --out build/lvs-cells
    lvs_cross_check.py run --cli hefesto-cli --ohmic ohmic --cells build/lvs-cells --out build/lvs-cross-check
"""
from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
import re
import shutil
import subprocess
import sys
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CASES = ROOT / "tests" / "golden" / "LVS" / "cases"
REVIEWED = ROOT / "tests" / "lvs_cross_check" / "reviewed.toml"
PDKS = ("sky130", "gf180mcu", "ihp")
CELL = "beta_inv"
TIMEOUT_S = 60

MATCH, MISMATCH, NO_VERDICT = "match", "mismatch", "no verdict"
VERDICTS = (MATCH, MISMATCH, NO_VERDICT)
RIGHT = ("hefesto", "ohmic", "both", "open")
SPICE_SUFFIXES = {".spice", ".sp", ".spi", ".ckt", ".cdl", ".cir"}
# They choose what is printed, not what is compared.
NEUTRAL_OPTIONS = {"-json", "-list"}


@dataclass(frozen=True)
class Side:
    path: str  # relative to the folder of the comparison
    cell: str


@dataclass
class Comparison:
    name: str
    group: str  # golden, cell or fault
    layout: Side
    schematic: Side
    source: Path | None = None  # the folder to copy
    files: dict[str, str] = field(default_factory=dict)  # written over the copy
    setup: str = "{}"
    setup_root: str | None = None


@dataclass
class Result:
    comparison: Comparison
    hefesto: str
    ohmic: str

    @property
    def agrees(self) -> bool:
        return self.hefesto == self.ohmic != NO_VERDICT


# --- verdicts -----------------------------------------------------------------


def hefesto_verdict(code: int | None, report: str) -> str:
    """The verdict of the exit code (0 clean, 1 any other completed comparison, such as a match with
    property or port errors; lvs-command "Headless LVS"), when comp.out has a final result and does not
    contradict a clean one."""
    finals = list(re.finditer(r"^Final result: *(.*)$", report, re.M))
    if not finals:
        return NO_VERDICT
    tail = report[finals[-1].start():]
    clean = "Circuits match uniquely." in tail and "property errors" not in tail.lower()
    if code == 1:
        return MISMATCH
    return MATCH if code == 0 and clean else NO_VERDICT


def ohmic_verdict(code: int | None, output: str) -> str:
    """The verdict of `ohmic lvs --json`; its status and its exit code must say the same."""
    try:
        status = json.loads(output).get("status")
    except (ValueError, AttributeError):
        return NO_VERDICT
    return {(0, "match"): MATCH, (3, "mismatch"): MISMATCH}.get((code, status), NO_VERDICT)


# --- golden cases ---------------------------------------------------------------


def words(text: str) -> list[str]:
    """The words of a Tcl command made of plain and braced words."""
    return [m.group(1) if m.group(1) is not None else m.group(2) for m in re.finditer(r"\{([^{}]*)\}|(\S+)", text)]


def setup_statements(text: str) -> list[str]:
    return [line.strip() for line in text.splitlines() if line.strip() and not line.strip().startswith("#")]


def golden_comparison(case: Path) -> Comparison | str:
    """The comparison of a case, or why it cannot be given to ohmic."""
    commands = re.findall(r"\[catch \{(.*)\} result\]", (case / "input" / "run.tcl").read_text(encoding="utf-8", errors="replace"))
    if not commands:
        return "no command found in run.tcl"
    command = words(commands[0])
    if command[0] != "lvs":
        return f"`{command[0]}` runs before the comparison"
    if len(command) < 3 or any(len(w.split()) != 2 for w in command[1:3]):
        return "the call names no file and cell for each side"
    sides = [Side(*w.split()) for w in command[1:3]]
    for side in sides:
        path = case / side.path
        if path.suffix not in SPICE_SUFFIXES:
            return f"{side.path} is not a SPICE or CDL file"
        if not path.is_file():
            return f"{side.path} does not exist"
    options = [w for w in command[5:] if w not in NEUTRAL_OPTIONS]
    if options:
        return f"option {' '.join(options)} has no counterpart"
    setup = command[3] if len(command) > 3 else ""
    # Without a name lvs reads setup.tcl of the current folder.
    setup_path = case / (setup or "setup.tcl")
    if setup and setup != "nosetup" and not setup_path.is_file():
        return f"the setup file {setup} does not exist"
    if setup_path.is_file():
        statements = setup_statements(setup_path.read_text(encoding="utf-8", errors="replace"))
        if statements:
            return f"setup statement `{statements[0]}` is not translated"
    return Comparison(case.name, "golden", *sides, source=case, setup=f"{{{setup}}}")


def golden_comparisons(cases: Path) -> tuple[list[Comparison], dict[str, str]]:
    comparable, excluded = [], {}
    for case in sorted(p for p in cases.iterdir() if (p / "input" / "run.tcl").is_file()):
        found = golden_comparison(case)
        if isinstance(found, str):
            excluded[case.name] = found
        else:
            comparable.append(found)
    return comparable, excluded


# --- PDK cells and planted faults ------------------------------------------------


def _body(netlist: str) -> tuple[list[str], list[int]]:
    """Lines, and the indices of the device lines."""
    lines = netlist.splitlines()
    head = next(i for i, line in enumerate(lines) if line.lower().startswith(".subckt "))
    devices = [i for i in range(head + 1, len(lines)) if re.match(r"[xmXM]\S", lines[i])]
    if len(devices) < 2:
        raise ValueError("a planted fault needs a cell with at least two devices")
    return lines, devices


def plant(netlist: str, fault: str) -> str:
    """The netlist of an inverter (device lines `name drain gate source bulk model sizes`) with one fault."""
    lines, devices = _body(netlist)
    first = lines[devices[0]].split()
    drain, gate = first[1], first[2]
    if fault == "open":
        first[1] = f"{drain}_open"
        lines[devices[0]] = " ".join(first)
    elif fault == "short":
        for i in devices:
            lines[i] = " ".join(drain if k and w == gate else w for k, w in enumerate(lines[i].split()))
    elif fault == "pins":
        # The labels of two pins are exchanged. The order of the ports alone is no fault.
        swap = {drain: gate, gate: drain}
        for i in devices:
            name, *rest = lines[i].split()
            lines[i] = " ".join([name, *(swap.get(w, w) for w in rest)])
    elif fault == "size":
        number = re.compile(r"(?<=\sw=)[0-9.]+", re.I)
        changed = number.sub(lambda m: f"{float(m.group()) * 2:g}", lines[devices[0]], count=1)
        if changed == lines[devices[0]]:
            raise ValueError("no width to change")
        lines[devices[0]] = changed
    elif fault == "missing":
        del lines[devices[0]]
    else:
        raise ValueError(f"unknown fault {fault}")
    return "\n".join(lines) + "\n"


FAULTS = ("open", "short", "pins", "size", "missing")


def cell_comparisons(cells: Path) -> list[Comparison]:
    """The cells that `collect` stored, and their copies with a planted fault. A PDK that is missing
    gives no comparison; the recorded number of comparisons then fails the check."""
    found = []
    for pdk in PDKS:
        folder = (cells / pdk).resolve()
        if not (folder / "layout.spice").is_file():
            continue
        sides = (Side("layout.spice", CELL), Side("schematic.spice", CELL))
        common = {"source": folder, "setup": f"{{{folder / 'setup.tcl'}}}", "setup_root": str(folder)}
        found.append(Comparison(f"{pdk}-{CELL}", "cell", *sides, **common))
        layout = (folder / "layout.spice").read_text(encoding="utf-8")
        for fault in FAULTS:
            found.append(Comparison(f"{pdk}-{CELL}-{fault}", "fault", *sides,
                                    files={"layout.spice": plant(layout, fault)}, **common))
    return found


def collect(build: Path, out: Path) -> int:
    """Copies the netlists of the Beta `lvs` step and the setup file that it used."""
    sys.path.insert(0, str(ROOT / "tests" / "e2e" / "beta"))
    import run_beta  # noqa: PLC0415 (only this command needs it)

    for pdk in PDKS:
        work = build / "tests" / "e2e" / "beta" / f"{pdk}-lvs"
        setup, _ = run_beta.setup_file(ROOT, pdk)
        files = {"layout.spice": work / "layout" / f"{CELL}_ext.spice",
                 "schematic.spice": work / "schematic" / f"{CELL}_lvs.spice", "setup.tcl": setup}
        missing = [str(path) for path in files.values() if not path.is_file()]
        if missing:
            print(f"error: {pdk}: not found: {', '.join(missing)}", file=sys.stderr)
            return 1
        (out / pdk).mkdir(parents=True, exist_ok=True)
        for name, path in files.items():
            shutil.copyfile(path, out / pdk / name)
    return 0


# --- running ----------------------------------------------------------------------


def _run(args: list[str], cwd: Path, log: Path) -> tuple[int | None, str]:
    """Exit code (None after the time limit) and standard output; both streams go to `log`."""
    try:
        done = subprocess.run(args, cwd=cwd, capture_output=True, timeout=TIMEOUT_S, check=False)
        code, out, err = done.returncode, done.stdout, done.stderr
    except subprocess.TimeoutExpired as stopped:
        code, out, err = None, stopped.stdout or b"", stopped.stderr or b""
    text = out.decode("utf-8", "replace")
    log.write_text(f"{' '.join(args)}\nexit code: {code}\n{text}\n{err.decode('utf-8', 'replace')}", encoding="utf-8")
    return code, text


def _prepare(comparison: Comparison, folder: Path) -> Path:
    if comparison.source:
        shutil.copytree(comparison.source, folder, ignore=shutil.ignore_patterns("expected"))
    else:
        folder.mkdir(parents=True)
    for name, text in comparison.files.items():
        (folder / name).write_text(text, encoding="utf-8")
    return folder


def run_hefesto(cli: str, comparison: Comparison, folder: Path) -> str:
    _prepare(comparison, folder)
    a, b = comparison.layout, comparison.schematic
    script = folder / "cross_check.tcl"
    script.write_text(f"lvs {{{a.path} {a.cell}}} {{{b.path} {b.cell}}} {comparison.setup} cross_check.out\nquit\n",
                      encoding="utf-8")
    root = [f"--pdk-root={comparison.setup_root}"] if comparison.setup_root else []
    code, _ = _run([cli, "--netgen", "--no-log", *root, str(script)], folder, folder / "hefesto.log")
    report = folder / "cross_check.out"
    return hefesto_verdict(code, report.read_text(encoding="utf-8", errors="replace") if report.is_file() else "")


def run_ohmic(ohmic: str, comparison: Comparison, folder: Path) -> str:
    _prepare(comparison, folder)
    a, b = comparison.layout, comparison.schematic
    # ohmic takes the first line of every netlist as its title, netgen does not.
    for path in {folder / a.path, folder / b.path} | {p for p in folder.rglob("*") if p.suffix in SPICE_SUFFIXES}:
        path.write_bytes(b"* title\n" + path.read_bytes())
    code, out = _run([ohmic, "lvs", a.path, b.path, "--layout-cell", a.cell, "--schematic-cell", b.cell,
                      "--dialect", "ngspice", "--json"], folder, folder / "ohmic.log")
    return ohmic_verdict(code, out)


def compare(cli: str, ohmic: str, comparison: Comparison, out: Path) -> Result:
    folder = out / comparison.name
    return Result(comparison, run_hefesto(cli, comparison, folder / "hefesto"),
                  run_ohmic(ohmic, comparison, folder / "ohmic"))


# --- reviewed differences ----------------------------------------------------------


def load_reviewed(path: Path) -> tuple[int, dict[str, dict[str, str]]]:
    data = tomllib.loads(path.read_text(encoding="utf-8"))
    entries = data.get("difference", {})
    for name, entry in entries.items():
        if (entry.get("hefesto") not in VERDICTS or entry.get("ohmic") not in VERDICTS
                or entry.get("right") not in RIGHT or not entry.get("reason", "").strip()):
            raise ValueError(f"{path.name}: {name}: needs hefesto, ohmic, right ({', '.join(RIGHT)}) and reason")
    return int(data["comparisons"]), entries


def problems(results: list[Result], recorded: int, entries: dict[str, dict[str, str]]) -> list[str]:
    found = []
    for r in results:
        name, answers = r.comparison.name, f"Hefesto: {r.hefesto}, ohmic: {r.ohmic}"
        entry = entries.get(name)
        if r.comparison.group == "fault" and r.hefesto != MISMATCH:
            found.append(f"{name}: Hefesto does not find the planted fault ({answers})")
        elif r.agrees and entry:
            found.append(f"{name}: the programs agree ({r.hefesto}); remove its entry")
        elif not r.agrees and not entry:
            found.append(f"{name}: difference without an entry ({answers})")
        elif entry and (entry["hefesto"], entry["ohmic"]) != (r.hefesto, r.ohmic):
            found.append(f"{name}: the answers changed ({answers}; reviewed: {entry['hefesto']}, {entry['ohmic']})")
    names = {r.comparison.name for r in results}
    found += [f"{name}: entry without a comparison" for name in entries if name not in names]
    if len(results) < recorded:
        found.append(f"only {len(results)} comparisons ran, {recorded} are recorded")
    return found


def summary(results: list[Result], excluded: dict[str, str], found: list[str]) -> str:
    lines = ["# LVS cross-check", "", "| Group | Comparisons | Agree | Differ | No verdict |", "|---|---|---|---|---|"]
    for group in ("golden", "cell", "fault"):
        rows = [r for r in results if r.comparison.group == group]
        silent = sum(NO_VERDICT in (r.hefesto, r.ohmic) for r in rows)
        agree = sum(r.agrees for r in rows)
        lines.append(f"| {group} | {len(rows)} | {agree} | {len(rows) - agree - silent} | {silent} |")
    lines += ["", f"Golden cases that are not comparable: {len(excluded)}", ""]
    lines += ["No problem found." if not found else "## Problems", ""]
    lines += [f"- {text}" for text in found]
    return "\n".join(lines) + "\n"


def run(args: argparse.Namespace) -> int:
    recorded, entries = load_reviewed(args.reviewed)
    comparisons, excluded = golden_comparisons(args.cases)
    comparisons += cell_comparisons(args.cells)
    cli, ohmic = (shutil.which(p) for p in (args.cli, args.ohmic))
    if not cli or not ohmic:
        print(f"error: no program {args.ohmic if cli else args.cli}", file=sys.stderr)
        return 2
    cli, ohmic = str(Path(cli).resolve()), str(Path(ohmic).resolve())
    out = args.out.resolve()
    if out.exists() and any(out.iterdir()):
        print(f"error: {out} is not empty", file=sys.stderr)
        return 2
    out.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        results = list(pool.map(lambda c: compare(cli, ohmic, c, out), comparisons))
    found = problems(results, recorded, entries)
    (out / "results.json").write_text(json.dumps({
        "results": [{"name": r.comparison.name, "group": r.comparison.group, "hefesto": r.hefesto, "ohmic": r.ohmic}
                    for r in results],
        "not_comparable": excluded, "problems": found}, indent=2) + "\n", encoding="utf-8")
    text = summary(results, excluded, found)
    (out / "summary.md").write_text(text, encoding="utf-8")
    print(text)
    return 1 if found else 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    commands = parser.add_subparsers(dest="command", required=True)
    c = commands.add_parser("collect", help="copy the Beta cells out of a build tree")
    c.add_argument("--build", type=Path, required=True)
    c.add_argument("--out", type=Path, required=True)
    r = commands.add_parser("run", help="run and check every comparison")
    r.add_argument("--cli", required=True, help="hefesto-cli")
    r.add_argument("--ohmic", required=True)
    r.add_argument("--cells", type=Path, required=True, help="the folder that collect wrote")
    r.add_argument("--out", type=Path, required=True, help="a new folder for inputs, reports and the summary")
    r.add_argument("--cases", type=Path, default=CASES)
    r.add_argument("--reviewed", type=Path, default=REVIEWED)
    r.add_argument("--jobs", type=int, default=min(4, os.cpu_count() or 1))
    args = parser.parse_args(argv)
    return collect(args.build, args.out) if args.command == "collect" else run(args)


if __name__ == "__main__":
    sys.exit(main())

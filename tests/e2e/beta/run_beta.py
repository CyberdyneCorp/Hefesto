#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Desktop Beta flow steps (Q-SIM-27; m9-lvs-simulation task 20.2): layout to post-layout simulation.

    run_beta.py --cli <hefesto-cli> --source-dir <Hefesto checkout> --pdk sky130|gf180mcu|ihp
                --work <dir> [--step layout|schematic|simulate|extract|lvs|lvs-sch|lvs-broken|lvs-broken-sch|
                       lvs-pdkcell|postlayout]

layout (default): runs tests/e2e/beta/<pdk>/beta_inv.tcl with the PDK's Magic rc file (so its tech
file and DRC rules) from the pinned data set in <source>/.cache/pdks/ciel (scripts/fetch_pdk.py, the
same pins as tests/unit/common/reference_data.hpp). Passes when the script reports zero DRC errors
and writes a non-empty GDS file.

schematic: draws beta_inv.sch (beta_inv_sch.tcl) and the testbench beta_tb.sch (beta_tb_sch.tcl)
with the PDK's xschem symbols from the xschem data set in <source>/.cache/pdks/xschem/ciel
(fetch_pdk.py <pdk>-xschem), using the PDK parameters of <pdk>/beta_sch.tcl, and netlists both.
Passes when beta_inv.spice has exactly the PDK's two transistors on the expected nets and
beta_tb.spice has the DUT, the four FO4 loads, both sources and the tpd measurements.

simulate: the schematic step, then `sim` in hefesto-cli runs beta_tb.spice as a raw deck with the
model include of the PDK descriptor (`sim pdk <variant>`; the ngspice set of fetch_pdk.py
<pdk>-ngspice is the PDK root). Passes when the job completes and its log (sim/<job>/log.txt) has
the measurements tpd_hl, tpd_lh and tpd. The engine is hefesto-simd with the ngspice adapter
(HEFESTO_BUILD_NGSPICE); hefesto-cli starts the worker next to its own executable, so the step links
the three files into <work>/engine. Skipped without the engine or the ngspice set.

extract: the layout step, then `extract all` and `ext2spice lvs` with the PDK's rc file. Passes when
beta_inv_ext.spice has the `.subckt beta_inv` with ports A, Y, VDD, VSS and exactly the PDK's two
transistors.

lvs: the extract and schematic steps (in <work>/layout and <work>/schematic), then `lvs` on the
extracted netlist and the LVS-mode netlist of beta_inv.sch (`schematic netlist -lvs`, beta_inv_lvs.spice;
row R10-BETA-1: the simulation netlist beta_inv.spice carries simulation-only properties) with the PDK's netgen setup file (sky130A from the sky130-xschem
set, gf180mcuD and ihp-sg13g2 from the <pdk>-netgen sets). Passes when the circuits match (exit 0
and `Circuits match uniquely.` in comp.out).

lvs-sch (M9 R9): the layout and schematic steps in one folder, then, in one Magic-mode session on a
PDK root that joins the Magic, xschem and netgen sets (<work>/pdk, copies of their libs.tech folders),
`lvs -layout beta_inv beta_inv.sch <setup> comp.out -json`: the layout is extracted and the schematic
netlisted in memory (not the pre-written beta_inv.spice). Passes on exit 0, `Circuits match
uniquely.` and a comp.json without bad nets, bad elements or property errors.

lvs-broken (M9 R9): as lvs-sch with the layout beta_inv_broken (beta_inv with the drain strip cut,
<pdk>/beta_inv_broken.tcl). Passes when the run reports the mismatch (exit 1, `Netlists do not
match.`), comp.json lists Y among the bad nets, and, when `lvs probe` is available, every layout
reference of net Y lies on Y's drawn geometry (BROKEN_Y_BOXES, in microns).

lvs-broken-sch (task 20.2, the schematic half of the broken-variant cross-probe): as lvs-sch with the clean
layout beta_inv against the broken schematic <work>/broken/beta_inv.sch (beta_inv_broken_sch.tcl: the pfet
drain on a net of its own, Y_CUT). Passes when its netlist has the cut, the run reports the mismatch (exit 1,
`Netlists do not match.`, Y among comp.json's bad nets), and every schematic place of `lvs probe net 2 Y`
is a wire, a label of Y or the nfet of the broken schematic.

lvs-pdkcell (ihp only; task 20.2, the PDK cross-check of design D19): as lvs-sch with the PDK's own
sg13g2_inv_1.sch (the ihp-xschem-sc set, fetch_pdk.py ihp-xschem-sc) in place of beta_inv.sch: the drawn
beta_inv must match it: `Netlists match uniquely`, a comp.json without bad nets, bad elements or property
errors, and a pin table that differs only where the PDK schematic has VDD and VSS as labelled nodes instead of
pins (`(no pin, node is VDD)`; its symbol passes them as `extra` attributes; decision row BETA-CLOSE-1).

postlayout (M9 R10): the simulate step in <work>/schematic, the layout step in <work>/layout, then, in
one Magic-mode session on a PDK root that joins the Magic and ngspice sets, beta_tb rebuilt around the
layout DUT (`sim dut layout beta_inv -parasitics rc`: extraction with resistance and capacitance): the
DUT call becomes the port bindings, the four FO4 loads stay the schematic inverter, and the sources,
`.tran` and the measurements are those of beta_tb.spice. Passes when the job completes with tpd_hl,
tpd_lh and tpd, and tpd is within 30 % of the schematic run. Needs the engine, like simulate.

Exit status 77 (CTest SKIP_RETURN_CODE) when the step's PDK set (or the engine) is absent.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SKIP = 77
PDKS = {  # pdk: (ciel family, pin variable in scripts/fetch_pdk.py, variant)
    "sky130": ("sky130", "OPEN_PDKS_PIN", "sky130A"),
    "gf180mcu": ("gf180mcu", "OPEN_PDKS_PIN", "gf180mcuD"),
    "ihp": ("ihp-sg13", "IHP_PIN", "ihp-sg13g2"),
}
SYSTEM_SYMBOLS = HERE.parents[2] / "assets" / "schematic" / "xschem_library"
PIN_BOX = re.compile(r"^B 5 (\S+) (\S+) (\S+) (\S+) \{(.*)\}\s*$")
PIN_NAME = re.compile(r"(?:^|\s)name=(\S+)")
SYM_VAR = re.compile(r"^set (\w+_SYM) (\S+)\s*$", re.MULTILINE)


def pdk_root(source: Path, pdk: str, store: str = "") -> tuple[Path, str]:
    """The `versions/<pin>` directory of the PDK set under .cache/pdks[/<store>] and its variant."""
    family, pin_name, variant = PDKS[pdk]
    text = (source / "scripts" / "fetch_pdk.py").read_text(encoding="utf-8")
    pin = re.search(rf'^{pin_name} = "([0-9a-f]+)"', text, re.MULTILINE).group(1)
    base = source / ".cache" / "pdks" / store if store else source / ".cache" / "pdks"
    return base / "ciel" / family / "versions" / pin, variant


def run_cli(cmd: list[str], work: Path, env: dict[str, str]) -> tuple[int, str]:
    proc = subprocess.run(cmd, cwd=work, env=env, capture_output=True, text=True, timeout=600, check=False)
    output = proc.stdout + proc.stderr
    print(output)
    return proc.returncode, output


# ---------------------------------------------------------------- layout step

def check_layout(output: str, gds: Path) -> list[str]:
    problems = []
    count = re.search(r"^BETA drc (\d+)\s*$", output, re.MULTILINE)
    if not count:
        problems.append("no DRC count reported")
    elif count.group(1) != "0":
        why = re.search(r"^BETA why (.*)$", output, re.MULTILINE)
        problems.append(f"{count.group(1)} DRC errors: {why.group(1) if why else ''}")
    if not gds.is_file() or gds.stat().st_size == 0:
        problems.append(f"no GDS file {gds}")
    return problems


def layout_script(pdk: str, cell: str) -> str:
    """beta_inv.tcl drawn as `cell`; beta_inv_broken also runs <pdk>/beta_inv_broken.tcl before
    `finish`. The script runs sandboxed with the work directory as its root, so the helpers are
    prepended instead of sourced from the checkout."""
    body = (HERE / pdk / "beta_inv.tcl").read_text(encoding="utf-8")
    if cell != "beta_inv":
        cut = (HERE / pdk / f"{cell}.tcl").read_text(encoding="utf-8")
        body = body.replace("load beta_inv\n", f"load {cell}\n").replace(
            "finish beta_inv\n", cut + f"\nfinish {cell}\n")
    return (HERE / "beta_common.tcl").read_text(encoding="utf-8") + "\n" + body


def draw_layout(cli: str, source: Path, pdk: str, work: Path, cell: str = "beta_inv") -> tuple[int, str]:
    """Draws `cell` in `work`; (SKIP, "") without the PDK set."""
    root, variant = pdk_root(source, pdk)
    rc = root / variant / "libs.tech" / "magic" / f"{variant}.magicrc"
    if not rc.is_file():
        print(f"SKIP: PDK data set not installed ({rc}); run scripts/fetch_pdk.py")
        return SKIP, ""
    for suffix in (".mag", ".gds", ".ext"):  # the layout's files only (beta_inv.sch may share the folder)
        (work / f"{cell}{suffix}").unlink(missing_ok=True)
    script = work / f"run_{cell}.tcl"
    script.write_text(layout_script(pdk, cell), encoding="utf-8")
    cmd = [cli, "--trust-pdk", variant, "--magic", "-dnull", "-noconsole", "-rcfile", str(rc), str(script)]
    return run_cli(cmd, work, dict(os.environ, PDK_ROOT=str(root), PDK=variant))


def layout_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    status, output = draw_layout(cli, source, pdk, work)
    if status == SKIP and not output:
        return SKIP
    return report(check_layout(output, work / "beta_inv.gds"), status)


# ------------------------------------------------------------- schematic step

def symbol_pins(path: Path) -> dict[str, tuple[float, float]]:
    """Pin name -> centre of its pin box, from the `B 5` records of a .sym file."""
    pins = {}
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        box = PIN_BOX.match(line)
        name = PIN_NAME.search(box.group(5)) if box else None
        if name:
            x1, y1, x2, y2 = (float(box.group(i)) for i in range(1, 5))
            pins[name.group(1)] = ((x1 + x2) / 2, (y1 + y2) / 2)
    return pins


def find_symbol(reference: str, folders: list[Path]) -> Path:
    for folder in folders:
        for candidate in (folder / reference, folder / "devices" / reference):
            if candidate.is_file():
                return candidate
    raise FileNotFoundError(f"symbol {reference} not found in {', '.join(map(str, folders))}")


def pin_prelude(references: list[str], folders: list[Path]) -> str:
    """The Tcl PIN array of beta_schem_common.tcl for the symbols `references`."""
    lines = []
    for reference in references:
        for pin, (x, y) in symbol_pins(find_symbol(reference, folders)).items():
            lines.append(f"set {{PIN({reference},{pin})}} {{{x:g} {y:g}}}")
    return "\n".join(lines) + "\n"


def schematic_script(work: Path, pdk: str, body: str, folders: list[Path]) -> Path:
    variant = PDKS[pdk][2]
    params = (HERE / pdk / "beta_sch.tcl").read_text(encoding="utf-8")
    references = [m.group(2) for m in SYM_VAR.finditer(params)]
    if body == "beta_tb_sch.tcl":
        references.append("beta_inv.sym")
    script = work / f"run_{body}"
    script.write_text(f"set PDK_VARIANT {variant}\n" + pin_prelude(references, folders) + params + "\n" +
                      (HERE / "beta_schem_common.tcl").read_text(encoding="utf-8") + "\n" +
                      (HERE / body).read_text(encoding="utf-8"), encoding="utf-8")
    return script


def tcl_value(params: str, name: str) -> str:
    match = re.search(rf"^set {name} (\S+)\s*$", params, re.MULTILINE)
    return match.group(1) if match else ""


def device_lines(netlist: str) -> list[list[str]]:
    """The tokens of each element line (not comments, not dot cards)."""
    return [line.split() for line in netlist.splitlines() if line[:1].isalpha()]


def tcl_pairs(params: str, name: str) -> set[str]:
    """`key=value` for each pair of the braced Tcl list `set <name> {key value ...}`."""
    match = re.search(rf"^set {name} \{{(.*)\}}\s*$", params, re.MULTILINE)
    words = match.group(1).split() if match else []
    return {f"{k}={v}" for k, v in zip(words[::2], words[1::2])}


def check_fet(lines: list[list[str]], model: str, nets: set[str], sizes: set[str], label: str) -> list[str]:
    found = [t for t in lines if model in (tok.lower() for tok in t)]
    if len(found) != 1:
        return [f"{label}: expected one device of model {model}, found {len(found)}"]
    missing = (nets | sizes) - set(found[0])
    return [f"{label} ({model}) lacks {sorted(missing)}: {' '.join(found[0])}"] if missing else []


def check_inv_netlist(text: str, params: str) -> list[str]:
    lines = device_lines(text)
    problems = [] if len(lines) == 2 else [f"beta_inv.spice: expected 2 devices, found {len(lines)}"]
    for kind, rail in (("NMOS", "VSS"), ("PMOS", "VDD")):
        model = tcl_value(params, f"{kind}_MODEL").lower()
        sizes = tcl_pairs(params, f"{kind}_PROPS")
        problems += check_fet(lines, model, {"Y", "A", rail}, sizes, kind.lower())
    subckt = re.search(r"^\.subckt beta_inv (.*)$", text, re.MULTILINE | re.IGNORECASE)
    if not subckt or set(subckt.group(1).split()) != {"A", "Y", "VDD", "VSS"}:
        problems.append("beta_inv.spice: no `.subckt beta_inv` with ports A Y VDD VSS")
    return problems


def check_tb_netlist(text: str, params: str) -> list[str]:
    lines = device_lines(text)
    calls = [t for t in lines if t[0][0] in "xX" and t[-1] == "beta_inv"]
    expected = [{"in", "out", "vdd", "0"}] + [{"out", f"ld{k}", "vdd", "0"} for k in range(1, 5)]
    problems = [f"beta_tb.spice: no beta_inv call on nets {sorted(nets)}"
                for nets in expected if not any(nets <= set(t) for t in calls)]
    if len(calls) != 5:
        problems.append(f"beta_tb.spice: expected 5 beta_inv calls (DUT + FO4), found {len(calls)}")
    vdd = tcl_value(params, "VDD_NOMINAL")
    sources = [t for t in lines if t[0][0] in "vV"]
    if not any({"vdd", "0", vdd} <= set(t) for t in sources):
        problems.append(f"beta_tb.spice: no supply of {vdd} V between vdd and 0")
    if not any({"in", "0"} <= set(t) and "pulse(" in " ".join(t).lower() for t in sources):
        problems.append("beta_tb.spice: no pulse source on in")
    for card in (r"^\.tran ", r"^\.meas tran tpd_hl ", r"^\.meas tran tpd_lh ", r"^\.meas tran tpd "):
        if not re.search(card, text, re.MULTILINE | re.IGNORECASE):
            problems.append(f"beta_tb.spice: no line matching {card}")
    return problems


def schematic_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    root, variant = pdk_root(source, pdk, "xschem")
    xschem = root / variant / "libs.tech" / "xschem"
    if not (xschem / "xschemrc").is_file():
        print(f"SKIP: xschem data set not installed ({xschem}); run scripts/fetch_pdk.py {pdk}-xschem")
        return SKIP
    for old in list(work.glob("beta_inv.*")) + list(work.glob("beta_tb.*")):
        old.unlink()
    folders = [work, xschem, SYSTEM_SYMBOLS]
    env = dict(os.environ, PDK_ROOT=str(root), PDK=variant)
    params = (HERE / pdk / "beta_sch.tcl").read_text(encoding="utf-8")
    problems, status = [], 0
    for body, netlist, checker in (("beta_inv_sch.tcl", "beta_inv.spice", check_inv_netlist),
                                   ("beta_tb_sch.tcl", "beta_tb.spice", check_tb_netlist)):
        script = schematic_script(work, pdk, body, folders)
        code, _ = run_cli([cli, "--no-log", f"--pdk-root={root}", str(script)], work, env)
        status = status or code
        out = work / netlist
        if not out.is_file():
            problems.append(f"no netlist {out}")
            break
        problems += checker(out.read_text(encoding="utf-8"), params)
    return report(problems, status)


# -------------------------------------------------------------- simulate step

ADAPTER_NAMES = ("hefesto-ngspice-adapter.so", "hefesto-ngspice-adapter.dylib")
MEASURES = ("tpd_hl", "tpd_lh", "tpd")


def find_engine(cli: Path) -> tuple[Path, Path] | None:
    """hefesto-simd and the ngspice adapter of the build (or $HEFESTO_SIMD), when both exist."""
    candidates = [Path(os.environ["HEFESTO_SIMD"])] if os.environ.get("HEFESTO_SIMD") else []
    candidates += [cli.parent / "hefesto-simd", cli.parents[1] / "simd" / "hefesto-simd"]
    for simd in candidates:
        if not simd.is_file():
            continue
        for folder in (simd.parent, simd.parent.parent / "lib"):
            for name in ADAPTER_NAMES:
                if (folder / name).is_file():
                    return simd, folder / name
    return None


def link_into(src: Path, folder: Path) -> Path:
    target = folder / src.name
    if target.exists() or target.is_symlink():
        target.unlink()
    try:
        os.link(src, target)
    except OSError:
        shutil.copy2(src, target)
    return target


def engine_cli(cli: str, work: Path) -> Path | None:
    """hefesto-cli, hefesto-simd and the adapter side by side under <work>/engine (the worker host starts
    `hefesto-simd` next to its own executable); None when the build has no engine."""
    engine = find_engine(Path(cli))
    if engine is None:
        return None
    libraries = engine_library_folder(Path(cli), engine[1])
    folder, library_target = engine_layout(engine[1], libraries, work)
    for src in engine:
        link_into(src, folder)
    found = sorted(libraries.glob("libngspice-hefesto.*")) if libraries else []
    if found:
        library_target.mkdir(parents=True, exist_ok=True)
    for src in found:
        link_into(src, library_target)
    return link_into(Path(cli), folder)


def engine_library_folder(cli: Path, adapter: Path) -> Path | None:
    """The folder of libngspice-hefesto: beside the adapter (install layout) or the build tree's
    third_party/ngspice."""
    for folder in (adapter.parent, cli.resolve().parents[2] / "third_party" / "ngspice"):
        if any(folder.glob("libngspice-hefesto.*")):
            return folder
    return None


def engine_layout(adapter: Path, libraries: Path | None, work: Path) -> tuple[Path, Path]:
    """The folders under <work>/engine for the executables with the adapter, and for the library. On
    Linux the adapter's runpath is relative to it ($ORIGIN/../../third_party/ngspice in a build tree),
    so the copy keeps the build tree's relative placement (M9 R10 fix: Linux worker exit status 4)."""
    root = work / "engine"
    if libraries is None or libraries.resolve() == adapter.parent.resolve():
        root.mkdir(parents=True, exist_ok=True)
        return root, root
    here, there = adapter.parent.resolve(), libraries.resolve()
    common = Path(os.path.commonpath([here, there]))
    folder = root / here.relative_to(common)
    folder.mkdir(parents=True, exist_ok=True)
    return folder, root / there.relative_to(common)


# A measurement line of the job log: `O stdout tpd = 5.89e-11` (the stream tag since the R7 job log;
# M9 R10 fix: the step was written for `O tpd = ...` and never matched a real job log).
MEASURE_LINE = r"^O\s+(?:stdout\s+)?{name}\s*=\s*([-+0-9.eE]+)"


def check_measures(log: str) -> list[str]:
    """tpd_hl, tpd_lh and tpd on the job log's output lines, each a plausible gate delay."""
    values = measure_values(log)
    problems = [f"no measurement {name} in the job log" for name in MEASURES if name not in values]
    problems += [f"{name} = {value} s is not a gate delay" for name, value in values.items()
                 if not 0.0 < value < 1e-9]
    return problems


def simulate_script(variant: str) -> str:
    return (f"sim testbench new beta_tb\nsim pdk {variant}\nsim dut none beta_tb.spice\n"
            "set jobs [sim run -wait]\nputs \"BETA job [lindex $jobs 0]\"\nquit\n")


def measure_values(log: str) -> dict[str, float]:
    """The measurements of MEASURES found on the job log's output lines."""
    values = {}
    for name in MEASURES:
        match = re.search(MEASURE_LINE.format(name=name), log, re.MULTILINE)
        if match:
            values[name] = float(match.group(1))
    return values


def job_log(output: str, work: Path) -> tuple[str, list[str]]:
    """The log text of the job that the script announced with `BETA job <id>`, or the problem."""
    job = re.search(r"^BETA job (\S+)\s*$", output, re.MULTILINE)
    if not job:
        return "", ["the simulation job did not complete"]
    log = work / "sim" / job.group(1) / "log.txt"
    if not log.is_file():
        return "", [f"no job log {log}"]
    return log.read_text(encoding="utf-8", errors="replace"), []


def missing_osdi(work: Path) -> bool:
    """True (SKIP printed) when a failed job's log shows that the engine has no compiled-in OSDI model
    the PDK needs (sg13g2's PSP103: a library built without HEFESTO_NGSPICE_OSDI_DIR)."""
    for log in sorted(work.glob("sim/*/log.txt")):
        if "Unknown model type psp103va" in log.read_text(encoding="utf-8", errors="replace"):
            print("SKIP: the engine has no compiled-in sg13g2 OSDI models (PSP103); build libngspice-hefesto with "
                  "HEFESTO_NGSPICE_OSDI_DIR (third_party/ngspice/README.md, OSDI modules)")
            return True
    return False


def engine_or_skip(cli: str, source: Path, pdk: str, work: Path) -> tuple[Path, str, Path] | None:
    """(ngspice set root, variant, hefesto-cli beside the engine), or None (SKIP printed)."""
    root, variant = pdk_root(source, pdk, "ngspice")
    if not (root / variant / "libs.tech").is_dir():
        print(f"SKIP: ngspice data set not installed ({root / variant}); run scripts/fetch_pdk.py {pdk}-ngspice")
        return None
    runner = engine_cli(cli, work)
    if runner is None:
        print("SKIP: no simulation engine in this build (hefesto-simd and the ngspice adapter, HEFESTO_BUILD_NGSPICE)")
        return None
    return root, variant, runner


def simulate_schematic(cli: str, source: Path, pdk: str, work: Path, engine: tuple[Path, str, Path]
                       ) -> tuple[int, dict[str, float]]:
    """The schematic step, then beta_tb.spice through `sim`; (status, measurements)."""
    root, variant, runner = engine
    status = schematic_step(cli, source, pdk, work)
    if status != 0:
        return status, {}
    script = work / "run_simulate.tcl"
    script.write_text(simulate_script(variant), encoding="utf-8")
    code, output = run_cli([str(runner), "--no-log", f"--pdk-root={root}", str(script)], work, dict(os.environ))
    log, problems = job_log(output, work)
    if not log and missing_osdi(work):
        return SKIP, {}
    problems += check_measures(log) if log else []
    return report(problems, code), measure_values(log)


def simulate_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    engine = engine_or_skip(cli, source, pdk, work)
    if engine is None:
        return SKIP
    return simulate_schematic(cli, source, pdk, work, engine)[0]


# --------------------------------------------------------------- extract step

def check_extracted(text: str, params: str) -> list[str]:
    devices = [t for t in device_lines(text) if t[0][0] in "xXmM"]
    problems = [] if len(devices) == 2 else [f"beta_inv_ext.spice: expected 2 devices, found {len(devices)}"]
    for kind in ("NMOS", "PMOS"):
        model = tcl_value(params, f"{kind}_MODEL").lower()
        if not any(model in (tok.lower() for tok in t) for t in devices):
            problems.append(f"beta_inv_ext.spice: no {kind.lower()} of model {model}")
    subckt = re.search(r"^\.subckt beta_inv (.*)$", text, re.MULTILINE | re.IGNORECASE)
    if not subckt or not {"A", "Y", "VDD", "VSS"} <= set(subckt.group(1).split()):
        problems.append("beta_inv_ext.spice: no `.subckt beta_inv` with ports A Y VDD VSS")
    return problems


def extract_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    status = layout_step(cli, source, pdk, work)
    if status != 0:
        return status
    root, variant = pdk_root(source, pdk)
    rc = root / variant / "libs.tech" / "magic" / f"{variant}.magicrc"
    script = work / "run_extract.tcl"
    script.write_text("load beta_inv\nextract all\next2spice lvs\next2spice -o beta_inv_ext.spice\nquit -noprompt\n",
                      encoding="utf-8")
    cmd = [cli, "--trust-pdk", variant, "--magic", "-dnull", "-noconsole", "-rcfile", str(rc), str(script)]
    code, _ = run_cli(cmd, work, dict(os.environ, PDK_ROOT=str(root), PDK=variant))
    out = work / "beta_inv_ext.spice"
    if not out.is_file():
        return report([f"no extracted netlist {out}"], code)
    params = (HERE / pdk / "beta_sch.tcl").read_text(encoding="utf-8")
    return report(check_extracted(out.read_text(encoding="utf-8"), params), code)


# ------------------------------------------------------------------- lvs step

def setup_file(source: Path, pdk: str) -> tuple[Path, Path]:
    """The PDK's netgen setup file and the PDK root that holds it (passed as --pdk-root, which lets
    the session read it)."""
    root, variant = pdk_root(source, pdk, "xschem" if pdk == "sky130" else "netgen")
    return root / variant / "libs.tech" / "netgen" / f"{variant}_setup.tcl", root


def lvs_netlist(cli: str, source: Path, pdk: str, schematic: Path) -> tuple[int, Path]:
    """beta_inv.sch netlisted in LVS mode (`schematic netlist -lvs -topsubckt`) to beta_inv_lvs.spice.

    Row R10-BETA-1 (approved 2026-12-05 under the standing rule): the lvs step compares against the
    LVS-mode netlist, not the simulation netlist beta_inv.spice, whose sg13 devices carry the
    simulation-only `mm_ok=1` that the IHP setup file does not delete."""
    root, variant = pdk_root(source, pdk, "xschem")
    out = schematic / "beta_inv_lvs.spice"
    out.unlink(missing_ok=True)
    script = schematic / "run_lvs_netlist.tcl"
    script.write_text(f"schematic pdk {variant}\nschematic open beta_inv.sch\n"
                      "schematic netlist beta_inv_lvs.spice -lvs -topsubckt\nquit -noprompt\n", encoding="utf-8")
    code, _ = run_cli([cli, "--no-log", f"--pdk-root={root}", str(script)], schematic,
                      dict(os.environ, PDK_ROOT=str(root), PDK=variant))
    return (code if out.is_file() else report([f"no LVS-mode netlist {out}"], code or 1)), out


def lvs_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    setup, setup_root = setup_file(source, pdk)
    if not setup.is_file():
        print(f"SKIP: netgen setup file not installed ({setup}); run scripts/fetch_pdk.py")
        return SKIP
    layout, schematic = work / "layout", work / "schematic"
    for folder in (layout, schematic):
        folder.mkdir(parents=True, exist_ok=True)
    status = extract_step(cli, source, pdk, layout) or schematic_step(cli, source, pdk, schematic)
    if status != 0:
        return status
    status, netlist = lvs_netlist(cli, source, pdk, schematic)
    if status != 0:
        return status
    comp = work / "comp.out"
    comp.unlink(missing_ok=True)
    script = work / "run_lvs.tcl"
    script.write_text(f"lvs {{{layout / 'beta_inv_ext.spice'} beta_inv}} {{{netlist} beta_inv}} "
                      f"{{{setup}}} comp.out -json\nquit\n", encoding="utf-8")
    code, _ = run_cli([cli, "--no-log", f"--pdk-root={setup_root}", str(script)], work, dict(os.environ))
    if not comp.is_file():
        return report(["no comp.out"], code)
    text = comp.read_text(encoding="utf-8", errors="replace")
    problems = [] if "Circuits match uniquely." in text else ["the extracted netlist and beta_inv.spice differ (comp.out)"]
    return report(problems, code)


# ------------------------------------------------- lvs-sch and lvs-broken steps

# Y's drawn geometry in beta_inv_broken after the cut (microns, x1 y1 x2 y2): the Y pad and the strip
# above the cut, the pfet drain contact and the pfet drain diffusion (from <pdk>/beta_inv.tcl).
BROKEN_Y_BOXES = {
    "sky130": [(1.30, 1.30, 1.70, 1.85), (1.34, 1.25, 1.59, 2.68), (1.15, 2.00, 1.75, 3.00)],
    "gf180mcu": [(1.88, 1.60, 2.20, 3.77), (1.50, 3.00, 2.40, 4.22)],
    "ihp": [(1.00, 1.40, 1.26, 2.89), (0.83, 2.20, 1.33, 3.32)],
}
# Was a known gap of M9 R9 (`lvs probe net 2 Y` gave no schematic place for a net of an in-memory
# netlisted .sch); closed in M9 R10, so a missing schematic place fails the step. A net without wires
# has its first instance with a pin on the net as its origin, so the place may be the nfet or pfet.
SCHEMATIC_PROBE_KNOWN_GAP = False


def joined_pdk_root(source: Path, pdk: str, work: Path) -> tuple[Path, str] | None:
    """<work>/pdk/ciel/<family>/versions/<pin>: one PDK version directory whose libs.tech holds copies of
    the Magic, xschem and netgen folders (one PDK root for the rc file, the schematic symbols and the
    setup file); None when a set is absent."""
    magic, variant = pdk_root(source, pdk)
    xschem = pdk_root(source, pdk, "xschem")[0]
    netgen = xschem if pdk == "sky130" else pdk_root(source, pdk, "netgen")[0]
    parts = {"magic": magic, "xschem": xschem, "netgen": netgen}
    for name, root in parts.items():
        if not (root / variant / "libs.tech" / name).is_dir():
            print(f"SKIP: {name} data set not installed ({root / variant}); run scripts/fetch_pdk.py")
            return None
    version = magic.relative_to(source / ".cache" / "pdks")
    tech = work / "pdk" / version / variant / "libs.tech"
    tech.mkdir(parents=True, exist_ok=True)
    for name, root in parts.items():
        # Copied (a few MB): the session's file service does not follow links out of the PDK root.
        shutil.copytree(root / variant / "libs.tech" / name, tech / name, dirs_exist_ok=True)
    return work / "pdk" / version, variant


def lvs_sch_script(cell: str, schematic: str, variant: str, probe: bool) -> str:
    lines = [f"schematic pdk {variant}", f"load {cell}",
             f"set r [catch {{lvs -layout {cell} {schematic} {variant} comp.out -json}} msg]",
             'puts "BETA lvs $r"']
    if probe:
        for circuit in (1, 2):
            lines.append(f'if {{[catch {{lvs probe net {circuit} Y}} p]}} {{puts "BETA probe{circuit}-error $p"}} '
                         f'else {{puts "BETA probe{circuit} $p"}}')
        lines += ["box 0 0 1um 1um", 'puts "BETA scale [lindex [box values] 2]"']
    return "\n".join(lines + ["quit -noprompt"]) + "\n"


def run_lvs_sch(cli: str, work: Path, root: Path, variant: str, cell: str, schematic: str,
                probe: bool = False) -> tuple[int, str]:
    (work / "comp.out").unlink(missing_ok=True)
    (work / "comp.json").unlink(missing_ok=True)
    script = work / f"run_lvs_{cell}.tcl"
    script.write_text(lvs_sch_script(cell, schematic, variant, probe), encoding="utf-8")
    rc = root / variant / "libs.tech" / "magic" / f"{variant}.magicrc"
    cmd = [cli, "--trust-pdk", variant, f"--pdk-root={root}", "--magic", "-dnull", "-noconsole", "-rcfile",
           str(rc), str(script)]
    return run_cli(cmd, work, dict(os.environ, PDK_ROOT=str(root), PDK=variant))


def comp_json(work: Path) -> list | None:
    path = work / "comp.json"
    try:
        return json.loads(path.read_text(encoding="utf-8")) if path.is_file() else None
    except ValueError:
        return None


def check_clean(work: Path) -> list[str]:
    text = (work / "comp.out").read_text(encoding="utf-8", errors="replace") if (work / "comp.out").is_file() else ""
    problems = [] if "Circuits match uniquely." in text else ["comp.out has no `Circuits match uniquely.`"]
    data = comp_json(work)
    if data is None:
        return problems + ["no valid comp.json"]
    for pair in data:
        if pair.get("badnets") or pair.get("badelements") or pair.get("properties"):
            problems.append(f"comp.json pair {pair.get('name')} is not clean")
    return problems


def prepare_lvs(cli: str, source: Path, pdk: str, work: Path, cell: str) -> tuple[int, Path | None, str]:
    """Draws beta_inv.sch, then `cell`, in `work` (the schematic step clears beta_inv.*); (status, joined
    PDK root, variant)."""
    joined = joined_pdk_root(source, pdk, work)
    if joined is None:
        return SKIP, None, ""
    status = schematic_step(cli, source, pdk, work)
    if status != 0:
        return status, None, ""
    status, output = draw_layout(cli, source, pdk, work, cell)
    if not (work / f"{cell}.mag").is_file():
        return report([f"no layout {cell}.mag"], status or 1), None, ""
    return 0, joined[0], joined[1]


def lvs_sch_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    status, root, variant = prepare_lvs(cli, source, pdk, work, "beta_inv")
    if status != 0 or root is None:
        return status
    code, output = run_lvs_sch(cli, work, root, variant, "beta_inv", "beta_inv.sch")
    problems = check_clean(work)
    if "BETA lvs 0" not in output:
        problems.append("lvs -layout beta_inv beta_inv.sch raised an error")
    return report(problems, code)


# The PDK's own inverter schematic (design D19: the IHP cross-check netlist), in the ihp-xschem-sc set.
PDK_CELL_SCHEMATIC = "ihp-sg13g2/libs.ref/sg13g2_stdcell/sch/xschem/sg13g2_inv_1.sch"
# sg13g2_inv_1.sch labels its supplies with lab_pin, not port pins (its symbol passes VDD and VSS as `extra`
# attributes), so the comparison reports them as "(no pin, node is VDD)" on circuit 2 (decision row BETA-CLOSE-1).
PDK_CELL_SUPPLIES = ("VDD", "VSS")


def pin_rows(comp_out: str) -> list[tuple[str, str]]:
    """The (circuit 1, circuit 2) rows of comp.out's "Subcircuit pins:" table."""
    rows, inside = [], False
    for line in comp_out.splitlines():
        if line.startswith("Subcircuit pins:"):
            inside = True
        elif inside and "|" in line and not line.startswith(("Circuit 1:", "-")):
            left, right = (cell.strip() for cell in line.split("|", 1))
            rows.append((left, right))
        elif inside and rows and not line.startswith("-"):
            break
    return rows


def check_pdkcell(work: Path) -> list[str]:
    """Devices, nets and properties match uniquely; the pin table differs at most by the supplies that
    sg13g2_inv_1.sch has as labelled nodes instead of pins."""
    text = (work / "comp.out").read_text(encoding="utf-8", errors="replace") if (work / "comp.out").is_file() else ""
    problems = [] if "Netlists match uniquely" in text else ["comp.out has no `Netlists match uniquely`"]
    for left, right in pin_rows(text):
        if left != right and not (left in PDK_CELL_SUPPLIES and right == f"(no pin, node is {left})"):
            problems.append(f"pin row {left} | {right} is not a supply node of sg13g2_inv_1.sch")
    data = comp_json(work)
    if data is None:
        return problems + ["no valid comp.json"]
    for pair in data:
        if pair.get("badnets") or pair.get("badelements") or pair.get("properties"):
            problems.append(f"comp.json pair {pair.get('name')} has bad nets, elements or properties")
    return problems


def lvs_pdkcell_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    """The drawn beta_inv against the PDK's sg13g2_inv_1.sch (ihp only); the match (check_pdkcell) is required."""
    if pdk != "ihp":
        return report([f"lvs-pdkcell is the IHP cross-check; {pdk} has no PDK cell schematic in D19"], 1)
    cell = pdk_root(source, pdk, "xschem-sc")[0] / PDK_CELL_SCHEMATIC
    if not cell.is_file():
        print(f"SKIP: ihp-xschem-sc data set not installed ({cell}); run scripts/fetch_pdk.py ihp-xschem-sc")
        return SKIP
    status, root, variant = prepare_lvs(cli, source, pdk, work, "beta_inv")
    if status != 0 or root is None:
        return status
    shutil.copyfile(cell, work / cell.name)  # the session's file service reads below its folder
    code, output = run_lvs_sch(cli, work, root, variant, "beta_inv", cell.name)
    problems = check_pdkcell(work)
    if "BETA lvs 0" not in output:
        problems.append(f"lvs -layout beta_inv {cell.name} raised an error")
    # Exit 1 is the supply pins' "Top level cell failed pin matching."; check_pdkcell bounds it to them.
    return report(problems, 0 if code in (0, 1) else code)


# `lvs probe` places (lvs/cmd): {layout <cell> {<use path>} <x> <y> <type>} and
# {schematic <file> <kind> <index>}; layout points in the units of `box values`.
LAYOUT_PLACE = re.compile(r"\{layout (?:\{[^}]*\}|\S+) (?:\{[^}]*\}|\S+) (-?\d+) (-?\d+)")
SCHEMATIC_PLACE = re.compile(r"\{schematic (\{[^}]*\}|\S+) (\S+) (\d+)\}")


def probe_text(output: str, circuit: int) -> tuple[str, str]:
    """The result of `lvs probe net <circuit> Y` and its error text."""
    error = re.search(rf"^BETA probe{circuit}-error (.*)$", output, re.MULTILINE)
    if error:
        return "", error.group(1)
    found = re.search(rf"^BETA probe{circuit} (.*)$", output, re.MULTILINE)
    return (found.group(1), "") if found else ("", "no probe output")


def probe_points(output: str) -> tuple[list[tuple[float, float]], str]:
    """The layout points of `lvs probe net 1 Y`, in microns, and the probe's error text."""
    text, error = probe_text(output, 1)
    scale = re.search(r"^BETA scale (\S+)", output, re.MULTILINE)
    if error or not scale or float(scale.group(1)) <= 0:
        return [], error or "no scale"
    unit = float(scale.group(1))
    return [(float(x) / unit, float(y) / unit) for x, y in LAYOUT_PLACE.findall(text)], ""


def schematic_object(sch: Path, kind: str, index: int) -> str:
    """The `index`-th record of `kind` (instance: `C`, wire: `N`) of an xschem file, or ''."""
    tag = {"instance": "C", "wire": "N"}.get(kind)
    records = [line for line in sch.read_text(encoding="utf-8", errors="replace").splitlines()
               if tag and line.startswith(tag + " ")]
    return records[index] if 0 <= index < len(records) else ""


def check_schematic_probe(work: Path, output: str, sch: str = "beta_inv.sch", devices: str = "M[12]") -> list[str]:
    """`lvs probe net 2 Y` names an object of `sch` (relative to `work`) on net Y: a wire, a label of Y or one
    of the devices `devices` (a pattern of instance names)."""
    text, error = probe_text(output, 2)
    if error:
        return [f"lvs probe net 2 Y: {error}"]
    places = SCHEMATIC_PLACE.findall(text)
    if not places:
        if not SCHEMATIC_PROBE_KNOWN_GAP:
            return ["lvs probe net 2 Y gave no schematic place"]
        print("NOTE: lvs probe net 2 Y gives no schematic place (known gap SCHEMATIC_PROBE_KNOWN_GAP); "
              "schematic cross-probe not checked")
        return []
    problems = []
    for file, kind, index in places:
        record = schematic_object(work / sch, kind, int(index))
        if not file.strip("{}").endswith(sch) or not record:
            problems.append(f"schematic place {file} {kind} {index} is not an object of {sch}")
        elif kind == "instance" and not (re.search(r"\blab=Y\b", record) or re.search(rf"\bname={devices}\b", record)):
            problems.append(f"schematic place {kind} {index} is not a label or device of Y: {record}")
    return problems


def on_boxes(point: tuple[float, float], boxes: list[tuple[float, float, float, float]]) -> bool:
    x, y = point
    return any(x1 - 1e-6 <= x <= x2 + 1e-6 and y1 - 1e-6 <= y <= y2 + 1e-6 for x1, y1, x2, y2 in boxes)


def check_broken(work: Path) -> list[str]:
    text = (work / "comp.out").read_text(encoding="utf-8", errors="replace") if (work / "comp.out").is_file() else ""
    problems = [] if "Netlists do not match." in text else ["comp.out has no `Netlists do not match.`"]
    data = comp_json(work)
    if data is None:
        return problems + ["no valid comp.json"]
    if not any(re.search(r'"Y"', json.dumps(pair.get("badnets", []))) for pair in data):
        problems.append("comp.json does not list net Y among the bad nets")
    return problems


def check_probe(pdk: str, work: Path, output: str) -> list[str]:
    """Every layout point of `lvs probe net 1 Y` lies on Y's drawn geometry, and `lvs probe net 2 Y`
    names a schematic object of Y."""
    problems: list[str] = []
    points, error = probe_points(output)
    if error:
        problems.append(f"lvs probe net 1 Y: {error}")
    elif not points:
        problems.append("lvs probe net 1 Y gave no layout point")
    else:
        problems += [f"probe point {p} of Y is off Y's drawn geometry" for p in points
                     if not on_boxes(p, BROKEN_Y_BOXES[pdk])]
        problems += check_schematic_probe(work, output)
    return problems


def lvs_broken_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    status, root, variant = prepare_lvs(cli, source, pdk, work, "beta_inv_broken")
    if status != 0 or root is None:
        return status
    code, output = run_lvs_sch(cli, work, root, variant, "beta_inv_broken", "beta_inv.sch")
    problems = check_broken(work)
    if code != 1:
        problems.append(f"exit status {code}, expected 1 (a completed comparison that does not match)")
    # The cross-probe runs in a second session, so its exit status does not replace the one above.
    _, output = run_lvs_sch(cli, work, root, variant, "beta_inv_broken", "beta_inv.sch", probe=True)
    problems += check_probe(pdk, work, output)
    return report(problems, 0)


# ----------------------------------------------------------- lvs-broken-sch step

BROKEN_SCH = "broken/beta_inv.sch"
# After the cut only the nfet (the first device beta_inv_broken_sch.tcl places, M1) has a pin on Y.
BROKEN_SCH_DEVICES = "M1"


def check_broken_netlist(text: str, params: str) -> list[str]:
    """The broken schematic's netlist: the nfet drain on Y, the pfet drain on Y_CUT and not on Y."""
    lines = device_lines(text)
    problems = []
    for kind, on, off in (("NMOS", "Y", "Y_CUT"), ("PMOS", "Y_CUT", "Y")):
        model = tcl_value(params, f"{kind}_MODEL").lower()
        found = [t for t in lines if model in (tok.lower() for tok in t)]
        if len(found) != 1 or on not in found[0] or off in found[0]:
            problems.append(f"broken beta_inv.spice: the {kind.lower()} is not on {on} alone: {found}")
    return problems


def draw_broken_schematic(cli: str, source: Path, pdk: str, work: Path) -> tuple[int, list[str]]:
    """Draws beta_inv_broken_sch.tcl into <work>/broken (beta_inv.sch with the pfet drain cut from Y)."""
    root, variant = pdk_root(source, pdk, "xschem")
    xschem = root / variant / "libs.tech" / "xschem"
    broken = work / "broken"
    broken.mkdir(exist_ok=True)
    for old in broken.glob("beta_inv.*"):
        old.unlink()
    script = schematic_script(broken, pdk, "beta_inv_broken_sch.tcl", [broken, xschem, SYSTEM_SYMBOLS])
    code, _ = run_cli([cli, "--no-log", f"--pdk-root={root}", str(script)], broken,
                      dict(os.environ, PDK_ROOT=str(root), PDK=variant))
    netlist = broken / "beta_inv.spice"
    if not netlist.is_file() or not (work / BROKEN_SCH).is_file():
        return code or 1, [f"no broken schematic or netlist in {broken}"]
    params = (HERE / pdk / "beta_sch.tcl").read_text(encoding="utf-8")
    return code, check_broken_netlist(netlist.read_text(encoding="utf-8"), params)


def lvs_broken_sch_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    status, root, variant = prepare_lvs(cli, source, pdk, work, "beta_inv")
    if status != 0 or root is None:
        return status
    status, problems = draw_broken_schematic(cli, source, pdk, work)
    if status != 0 or problems:
        return report(problems, status)
    code, _ = run_lvs_sch(cli, work, root, variant, "beta_inv", BROKEN_SCH)
    problems = check_broken(work)
    if code != 1:
        problems.append(f"exit status {code}, expected 1 (a completed comparison that does not match)")
    # The cross-probe runs in a second session, so its exit status does not replace the one above.
    _, output = run_lvs_sch(cli, work, root, variant, "beta_inv", BROKEN_SCH, probe=True)
    problems += check_schematic_probe(work, output, BROKEN_SCH, BROKEN_SCH_DEVICES)
    return report(problems, 0)


# ------------------------------------------------------------- postlayout step

POSTLAYOUT_BAND = 0.30  # tpd of the rc post-layout run within 30 % of the schematic run (Q-SIM-27)
SUBCKT_LINE = re.compile(r"^\.subckt\s+beta_inv\s+(.*)$", re.MULTILINE | re.IGNORECASE)


def sim_pdk_root(source: Path, pdk: str, work: Path) -> tuple[Path, str] | None:
    """<work>/pdk/<version>: one PDK root whose libs.tech joins copies of the Magic set's magic folder
    and the whole ngspice set (the rc file, the extraction rules and the model descriptor's
    files in one store); None when a set is absent."""
    magic, variant = pdk_root(source, pdk)
    ngspice = pdk_root(source, pdk, "ngspice")[0]
    if not (magic / variant / "libs.tech" / "magic").is_dir() or not (ngspice / variant / "libs.tech").is_dir():
        print(f"SKIP: Magic or ngspice data set not installed ({magic}, {ngspice}); run scripts/fetch_pdk.py")
        return None
    version = magic.relative_to(source / ".cache" / "pdks")
    tech = work / "pdk" / version / variant / "libs.tech"
    tech.mkdir(parents=True, exist_ok=True)
    shutil.copytree(magic / variant / "libs.tech" / "magic", tech / "magic", dirs_exist_ok=True)
    # The whole ngspice set: sky130's model trees include libs.ref/sky130_fd_pr/spice.
    shutil.copytree(ngspice / variant, tech.parent, dirs_exist_ok=True)
    return work / "pdk" / version, variant


def joined_cards(text: str) -> list[list[str]]:
    """The cards of a SPICE netlist as words: title, blank and comment lines left out, `+` continuation
    lines joined to their card."""
    cards: list[list[str]] = []
    for line in text.splitlines()[1:]:
        words = line.split()
        if not words or words[0].startswith("*"):
            continue
        if words[0].startswith("+") and cards:
            cards[-1] += [w for w in [words[0][1:]] + words[1:] if w]
        elif not words[0].startswith("+"):
            cards.append(words)
    return cards


def spice_cards(text: str) -> tuple[list[list[str]], list[list[str]]]:
    """The cards outside `.subckt beta_inv` .. `.ends` (without `.end`) and the cards of that block."""
    outside: list[list[str]] = []
    block: list[list[str]] = []
    inside = False
    for words in joined_cards(text):
        head = words[0].lower()
        inside = inside or (head == ".subckt" and words[1:2] == ["beta_inv"])
        if inside:
            block.append(words)
        elif head != ".end":
            outside.append(words)
        inside = inside and head != ".ends"
    return outside, block


def port_order(text: str) -> list[str]:
    match = SUBCKT_LINE.search(text)
    return match.group(1).split() if match else []


def renamed(card: list[str]) -> str:
    """A card of the schematic beta_inv block, its subcircuit named beta_inv_sch."""
    words = list(card)
    if words[0].lower() in (".subckt", ".ends") and len(words) > 1:
        words[1] = "beta_inv_sch"
    return " ".join(words)


def postlayout_commands(tb: str, layout_ports: list[str]) -> list[str]:
    """The `sim` commands that rebuild beta_tb around the layout DUT: the DUT call (the beta_inv call on
    `in`) becomes the port bindings, by port name; the four FO4 loads keep the schematic inverter
    (beta_inv_sch, its block copied from beta_tb.spice); `.tran` is the analysis, and the sources and
    measurements stay as extra lines. A layout port the schematic does not have goes to ground."""
    cards, block = spice_cards(tb)
    schematic_ports = block[0][2:] if block else []
    commands = [f"sim extra add {{{renamed(card)}}}" for card in block]
    for card in cards:
        head = card[0].lower()
        if head[0] == "x" and card[-1] == "beta_inv" and "in" in card[1:-1]:
            nodes = dict(zip(schematic_ports, card[1:-1]))
            commands += [f"sim bind {port} {nodes.get(port, '0')}" for port in layout_ports]
        elif head[0] == "x" and card[-1] == "beta_inv":
            commands.append(f"sim extra add {{{' '.join(card[:-1] + ['beta_inv_sch'])}}}")
        elif head == ".tran":
            commands.append("sim analysis add tran " + " ".join(card[1:]))
        else:
            commands.append(f"sim extra add {{{' '.join(card)}}}")
    return commands


def postlayout_script(variant: str, commands: list[str], deck_only: bool) -> str:
    lines = ["load beta_inv", "sim testbench new beta_post", f"sim pdk {variant}",
             "sim dut layout beta_inv -parasitics rc"] + commands
    if deck_only:
        lines.append("sim deck write beta_post.cir")
    else:
        lines += ["sim deck write beta_post.cir", "set jobs [sim run -wait]", 'puts "BETA job [lindex $jobs 0]"']
    return "\n".join(lines + ["quit -noprompt"]) + "\n"


def run_postlayout(runner: Path, work: Path, root: Path, variant: str, script_text: str) -> tuple[int, str]:
    script = work / "run_postlayout.tcl"
    script.write_text(script_text, encoding="utf-8")
    rc = root / variant / "libs.tech" / "magic" / f"{variant}.magicrc"
    cmd = [str(runner), "--trust-pdk", variant, f"--pdk-root={root}", "--magic", "-dnull", "-noconsole",
           "-rcfile", str(rc), str(script)]
    return run_cli(cmd, work, dict(os.environ, PDK_ROOT=str(root), PDK=variant))


def check_band(schematic: dict[str, float], post: dict[str, float]) -> list[str]:
    if "tpd" not in schematic or "tpd" not in post:
        return ["tpd missing from the schematic or the post-layout run"]
    ratio = post["tpd"] / schematic["tpd"]
    print(f"BETA tpd schematic {schematic['tpd']:.4g} s, post-layout rc {post['tpd']:.4g} s (ratio {ratio:.3f})")
    if abs(ratio - 1.0) > POSTLAYOUT_BAND:
        return [f"post-layout tpd {post['tpd']:.4g} s is not within 30 % of the schematic's {schematic['tpd']:.4g} s"]
    return []


def postlayout_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    """Schematic run of beta_tb, then the drawn beta_inv as layout DUT with rc parasitics in the same
    testbench (FO4 loads, sources, measurements); tpd within 30 % of the schematic run."""
    engine = engine_or_skip(cli, source, pdk, work)
    joined = sim_pdk_root(source, pdk, work) if engine else None
    if engine is None or joined is None:
        return SKIP
    schematic, layout = work / "schematic", work / "layout"
    for folder in (schematic, layout):
        folder.mkdir(parents=True, exist_ok=True)
    status, reference = simulate_schematic(cli, source, pdk, schematic, engine)
    status = status or layout_step(cli, source, pdk, layout)
    if status != 0:
        return status
    root, variant = joined
    tb = (schematic / "beta_tb.spice").read_text(encoding="utf-8")
    # First session: the deck of the layout DUT alone, for the extracted subcircuit's ports.
    run_postlayout(engine[2], layout, root, variant, postlayout_script(variant, [], True))
    deck = layout / "beta_post.cir"
    layout_ports = port_order(deck.read_text(encoding="utf-8")) if deck.is_file() else []
    if not layout_ports:
        return report(["no `.subckt beta_inv` in the layout DUT's deck"], 1)
    commands = postlayout_commands(tb, layout_ports)
    code, output = run_postlayout(engine[2], layout, root, variant, postlayout_script(variant, commands, False))
    log, problems = job_log(output, layout)
    problems += check_measures(log) if log else []
    return report(problems + (check_band(reference, measure_values(log)) if log else []), code)


def report(problems: list[str], status: int) -> int:
    for p in problems:
        print(f"FAIL: {p}")
    return 1 if problems or status != 0 else 0


STEPS = {"layout": layout_step, "schematic": schematic_step, "simulate": simulate_step, "extract": extract_step,
         "lvs": lvs_step, "lvs-sch": lvs_sch_step, "lvs-broken": lvs_broken_step,
         "lvs-broken-sch": lvs_broken_sch_step, "lvs-pdkcell": lvs_pdkcell_step, "postlayout": postlayout_step}


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--cli", required=True)
    ap.add_argument("--source-dir", type=Path, required=True)
    ap.add_argument("--pdk", choices=sorted(PDKS), required=True)
    ap.add_argument("--work", type=Path, required=True)
    ap.add_argument("--step", choices=sorted(STEPS), default="layout")
    args = ap.parse_args(argv)
    cli, work, source = str(Path(args.cli).resolve()), args.work.resolve(), args.source_dir.resolve()
    work.mkdir(parents=True, exist_ok=True)
    return STEPS[args.step](cli, source, args.pdk, work)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

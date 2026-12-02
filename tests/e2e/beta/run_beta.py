#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Desktop Beta flow steps (Q-SIM-27; m9-lvs-simulation task 20.2): layout, schematic, simulate, extract, lvs.

    run_beta.py --cli <hefesto-cli> --source-dir <Hefesto checkout> --pdk sky130|gf180mcu|ihp
                --work <dir> [--step layout|schematic|simulate|extract|lvs|lvs-sch|lvs-broken]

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
the three files into <work>/bin. Skipped without the engine or the ngspice set.

extract: the layout step, then `extract all` and `ext2spice lvs` with the PDK's rc file. Passes when
beta_inv_ext.spice has the `.subckt beta_inv` with ports A, Y, VDD, VSS and exactly the PDK's two
transistors.

lvs: the extract and schematic steps (in <work>/layout and <work>/schematic), then `lvs` on the
extracted netlist and beta_inv.spice with the PDK's netgen setup file (sky130A from the sky130-xschem
set, gf180mcuD and ihp-sg13g2 from the <pdk>-netgen sets). Passes when the circuits match (exit 0
and `Circuits match uniquely.` in comp.out).

lvs-sch (M9 R9): the layout and schematic steps in one folder, then, in one Magic-mode session on a
PDK root that joins the Magic, xschem and netgen sets (<work>/pdk, copies of their libs.tech folders),
`lvs -layout beta_inv beta_inv.sch <setup> comp.out -json`: the layout is extracted and the schematic
netlisted in memory (not the pre-written beta_inv.spice). Passes on exit 0, `Circuits match
uniquely.` and a comp.json without bad nets, bad elements or property errors. For ihp it also runs
the PDK's sg13g2_inv_1.sch against beta_inv when the ihp-xschem set holds it (a match is expected:
the same two transistors; reported, not required, when the PDK cell's sizes differ).

lvs-broken (M9 R9): as lvs-sch with the layout beta_inv_broken (beta_inv with the drain strip cut,
<pdk>/beta_inv_broken.tcl). Passes when the run reports the mismatch (exit 1, `Netlists do not
match.`), comp.json lists Y among the bad nets, and, when `lvs probe` is available, every layout
reference of net Y lies on Y's drawn geometry (BROKEN_Y_BOXES, in microns).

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
    """hefesto-cli, hefesto-simd and the adapter side by side in <work>/bin (the worker host starts
    `hefesto-simd` next to its own executable); None when the build has no engine."""
    engine = find_engine(Path(cli))
    if engine is None:
        return None
    folder = work / "bin"
    folder.mkdir(parents=True, exist_ok=True)
    for src in engine:
        link_into(src, folder)
    return link_into(Path(cli), folder)


def check_measures(log: str) -> list[str]:
    """tpd_hl, tpd_lh and tpd on the job log's output lines, each a plausible gate delay."""
    problems = []
    for name in MEASURES:
        match = re.search(rf"^O\s*{name}\s*=\s*([-+0-9.eE]+)", log, re.MULTILINE)
        if not match:
            problems.append(f"no measurement {name} in the job log")
        elif not 0.0 < float(match.group(1)) < 1e-9:
            problems.append(f"{name} = {match.group(1)} s is not a gate delay")
    return problems


def simulate_script(variant: str) -> str:
    return (f"sim testbench new beta_tb\nsim pdk {variant}\nsim dut none beta_tb.spice\n"
            "set jobs [sim run -wait]\nputs \"BETA job [lindex $jobs 0]\"\nquit\n")


def simulate_step(cli: str, source: Path, pdk: str, work: Path) -> int:
    root, variant = pdk_root(source, pdk, "ngspice")
    if not (root / variant / "libs.tech").is_dir():
        print(f"SKIP: ngspice data set not installed ({root / variant}); run scripts/fetch_pdk.py {pdk}-ngspice")
        return SKIP
    runner = engine_cli(cli, work)
    if runner is None:
        print("SKIP: no simulation engine in this build (hefesto-simd and the ngspice adapter, HEFESTO_BUILD_NGSPICE)")
        return SKIP
    status = schematic_step(cli, source, pdk, work)
    if status != 0:
        return status
    script = work / "run_simulate.tcl"
    script.write_text(simulate_script(variant), encoding="utf-8")
    code, output = run_cli([str(runner), "--no-log", f"--pdk-root={root}", str(script)], work, dict(os.environ))
    job = re.search(r"^BETA job (\S+)\s*$", output, re.MULTILINE)
    if not job:
        return report(["the simulation job did not complete"], code)
    log = work / "sim" / job.group(1) / "log.txt"
    if not log.is_file():
        return report([f"no job log {log}"], code)
    return report(check_measures(log.read_text(encoding="utf-8", errors="replace")), code)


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
    comp = work / "comp.out"
    comp.unlink(missing_ok=True)
    script = work / "run_lvs.tcl"
    script.write_text(f"lvs {{{layout / 'beta_inv_ext.spice'} beta_inv}} {{{schematic / 'beta_inv.spice'} beta_inv}} "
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
PROBE_UNAVAILABLE = re.compile(r"unknown|ambiguous|bad option|usage|wrong # args|not implemented|no probe subcommand",
                               re.IGNORECASE)
PROBE_MISSING = re.compile(r"unable to find file 'probe'")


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
    if pdk == "ihp":
        ihp_cross_check(cli, work, root, variant)
    return report(problems, code)


def ihp_cross_check(cli: str, work: Path, root: Path, variant: str) -> None:
    """The PDK's sg13g2_inv_1.sch against beta_inv, when the ihp-xschem set holds it (reported only)."""
    found = sorted(root.glob(f"{variant}/libs.tech/xschem/**/sg13g2_inv_1.sch"))
    if not found:
        print("NOTE: sg13g2_inv_1.sch is not in the ihp-xschem set; the IHP cross-check is not run")
        return
    _, output = run_lvs_sch(cli, work, root, variant, "beta_inv", str(found[0]))
    text = (work / "comp.out").read_text(encoding="utf-8", errors="replace") if (work / "comp.out").is_file() else ""
    print(f"NOTE: IHP cross-check sg13g2_inv_1.sch: {'match' if 'Circuits match uniquely.' in text else 'differs'}")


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


def check_schematic_probe(work: Path, output: str) -> list[str]:
    """`lvs probe net 2 Y` names an object of beta_inv.sch on net Y: a wire or a label of Y."""
    text, error = probe_text(output, 2)
    if error:
        return [f"lvs probe net 2 Y: {error}"]
    places = SCHEMATIC_PLACE.findall(text)
    if not places:
        # Open item of M9 R9: the LVSCMD interface on this branch gives no schematic place for a net of
        # an in-memory netlisted .sch; checked as soon as it does.
        print("NOTE: lvs probe net 2 Y gives no schematic place in this build; schematic cross-probe not checked")
        return []
    problems = []
    for file, kind, index in places:
        record = schematic_object(work / "beta_inv.sch", kind, int(index))
        if not file.strip("{}").endswith("beta_inv.sch") or not record:
            problems.append(f"schematic place {file} {kind} {index} is not an object of beta_inv.sch")
        elif kind == "instance" and not re.search(r"\blab=Y\b", record):
            problems.append(f"schematic place {kind} {index} is not a label of Y: {record}")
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
    if PROBE_MISSING.search(output):
        error = "lvs probe is read as an lvs run (no probe subcommand)"
    if error and PROBE_UNAVAILABLE.search(error):
        print(f"NOTE: lvs probe is not available in this build ({error}); layout cross-probe not checked")
    elif error:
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
    # The cross-probe runs in a second session: before `lvs probe` exists, `lvs probe ...` is read as
    # an lvs run of a file `probe`, which would replace the exit status checked above.
    _, output = run_lvs_sch(cli, work, root, variant, "beta_inv_broken", "beta_inv.sch", probe=True)
    problems += check_probe(pdk, work, output)
    return report(problems, 0)


def report(problems: list[str], status: int) -> int:
    for p in problems:
        print(f"FAIL: {p}")
    return 1 if problems or status != 0 else 0


STEPS = {"layout": layout_step, "schematic": schematic_step, "simulate": simulate_step, "extract": extract_step,
         "lvs": lvs_step, "lvs-sch": lvs_sch_step, "lvs-broken": lvs_broken_step}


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

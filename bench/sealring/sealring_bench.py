#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Seal ring generation performance (openspec/changes/m13-tapeout-sealring design D16, task 14.1).

Workloads, each a hefesto-cli script on the pinned PDK technology (scripts/fetch_pdk.py sets sky130, ihp,
gf180mcu under --pdk-root); the timed part is Tcl's `time` around the one command, printed as
`sealring-us N`, so start-up and the technology load are not counted:

  sky130-caravel  `sealring generate sky130A 2920 3520`                       gate 250 ms (M3 Pro)
  ihp-2mm         `sealring generate ihp-sg13g2 2000 2000`                     gate 100 ms (M3 Pro)
  gf180-1x1       `sealring generate gf180mcuD 3932 5122 -outer`               gate 250 ms (M3 Pro)
  wrap-10mm       `sealring wrap sky130A` on a 10 x 10 mm top holding one use of a small cell arrayed
                  317 x 316 (100 172 elements)                                gate 500 ms (M3 Pro)
  cap-<recipe>    each recipe at the 50 000 um side limit: peak resident memory of the run minus that of
                  the same script without the command (the technology load)   gate 128 MiB (any machine)

The wall-time gates are the M3 Pro's (D16); on other machines (`--time-information`, the perf.yml job) the
times are reported only. The memory gate holds on every machine. The callgrind comparison with Magic's
`generate_gds.tcl` (D16 row 1) is not run by this script.

  python3 bench/sealring/sealring_bench.py --hefesto-cli build/macos-release/src/cli/hefesto-cli \\
      --pdk-root .cache/pdks [--workload NAME ...] [--repeat N] [--time-information] [--json out.json]

Exit status: 0 when every gate of the run is met, 1 otherwise, 2 on a setup error.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import resource
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TIME_LINE = re.compile(r"^sealring-us (\d+)\s*$", re.MULTILINE)
MEMORY_GATE = 128 << 20
VERSIONS = {"sky130A": ("sky130", "5740c4a81c42f9fe4af5ef2ee258a99151053d28"),
            "gf180mcuD": ("gf180mcu", "5740c4a81c42f9fe4af5ef2ee258a99151053d28"),
            "ihp-sg13g2": ("ihp-sg13", "5e6d592e4002946a4616f798c357f0f3c06cf3b6")}


@dataclass(frozen=True)
class Workload:
    name: str
    variant: str
    setup: tuple[str, ...]
    command: str
    gate_ms: float | None = None   # wall-time gate (M3 Pro), None for the memory workloads
    memory: bool = False           # gate the peak memory above the base script


def wrap_setup() -> tuple[str, ...]:
    # A 10 x 10 mm sky130A top: one use of a 2 um cell arrayed 317 x 316 at 31.5 um (100 172 elements).
    return ("load u", "box 0um 0um 2um 2um", "paint metal1", "load chip", "box 0um 0um 0um 0um", "getcell u",
            "select cell u_0", "array 317 316 31.5um 31.6um", "box 0um 0um 10000um 10000um", "paint comment")


WORKLOADS = (
    Workload("sky130-caravel", "sky130A", (), "sealring generate sky130A 2920 3520 -dir out -force", 250),
    Workload("ihp-2mm", "ihp-sg13g2", (), "sealring generate ihp-sg13g2 2000 2000 -dir out -force", 100),
    Workload("gf180-1x1", "gf180mcuD", (), "sealring generate gf180mcuD 3932 5122 -outer -dir out -force", 250),
    Workload("wrap-10mm", "sky130A", wrap_setup(), "sealring wrap sky130A -force", 500),
    Workload("cap-sky130A", "sky130A", (), "sealring generate sky130A 49988 49988 -dir cap -force", memory=True),
    Workload("cap-ihp-sg13g2", "ihp-sg13g2", (), "sealring generate ihp-sg13g2 49900 49900 -dir cap -force",
             memory=True),
    Workload("cap-gf180mcuD", "gf180mcuD", (), "sealring generate gf180mcuD 50000 50000 -outer -dir cap -force",
             memory=True),
)


def magic_dir(pdk_root: Path, variant: str) -> Path:
    family, version = VERSIONS[variant]
    return pdk_root / "ciel" / family / "versions" / version / variant / "libs.tech" / "magic"


def script(workload: Workload, base: bool = False) -> str:
    """The workload's script; the base script runs the set-up only (the memory reference)."""
    lines = ["drc off", "crashbackups stop", *workload.setup]
    if not base:
        lines += [f'puts "sealring-us [lindex [time {{{workload.command}}} 1] 0]"']
    return "\n".join([*lines, "quit -noprompt"]) + "\n"


def argv(cli: Path, pdk_root: Path, workload: Workload, script_path: Path) -> list[str]:
    rc = magic_dir(pdk_root, workload.variant) / f"{workload.variant}.magicrc"
    return [str(cli), "--no-log", "--trust-pdk", workload.variant, "--magic", "-dnull", "-noconsole", "-rcfile",
            str(rc), str(script_path)]


def run_once(cli: Path, pdk_root: Path, workload: Workload, base: bool) -> tuple[str, int]:
    """(stdout, peak resident bytes) of one run in a fresh folder, as a child of a fresh process."""
    with tempfile.TemporaryDirectory(prefix=f"sealring-{workload.name}-") as tmp:
        path = Path(tmp) / "bench.tcl"
        path.write_text(script(workload, base), encoding="utf-8")
        env = {**os.environ, "PDK_ROOT": str(magic_dir(pdk_root, workload.variant).parents[2]),
               "PDK": workload.variant, "HEFESTO_STATE_DIR": str(Path(tmp) / "state")}
        # A helper process runs hefesto-cli, so RUSAGE_CHILDREN holds this run's peak alone.
        probe = ("import resource,subprocess,sys;p=subprocess.run(sys.argv[2:],cwd=sys.argv[1],capture_output=True,"
                 "text=True);u=resource.getrusage(resource.RUSAGE_CHILDREN);"
                 "print(p.stdout+p.stderr);print('maxrss',u.ru_maxrss);sys.exit(p.returncode)")
        proc = subprocess.run([sys.executable, "-c", probe, tmp, *argv(cli, pdk_root, workload, path)],
                              env=env, capture_output=True, text=True, check=False)
        text = proc.stdout
        rss = int(re.findall(r"^maxrss (\d+)$", text, re.MULTILINE)[-1])
        rss = rss if sys.platform == "darwin" else rss * 1024
        if proc.returncode != 0:
            raise RuntimeError(f"{workload.name}: hefesto-cli exit {proc.returncode}\n{text[-2000:]}")
        return text, rss


def measure(cli: Path, pdk_root: Path, workload: Workload, repeat: int) -> dict:
    result: dict = {"workload": workload.name, "command": workload.command}
    if workload.memory:
        _, base = run_once(cli, pdk_root, workload, base=True)
        text, peak = run_once(cli, pdk_root, workload, base=False)
        result.update(base_bytes=base, peak_bytes=peak, above_base_bytes=max(0, peak - base),
                      gate_bytes=MEMORY_GATE)
        result["us"] = int(TIME_LINE.findall(text)[-1]) if TIME_LINE.search(text) else None
        return result
    times = []
    for _ in range(repeat):
        text, _ = run_once(cli, pdk_root, workload, base=False)
        found = TIME_LINE.findall(text)
        if not found:
            raise RuntimeError(f"{workload.name}: no sealring-us line\n{text[-2000:]}")
        times.append(int(found[-1]))
    result.update(us=min(times), runs_us=times, gate_ms=workload.gate_ms)
    return result


def verdict(result: dict, time_information: bool) -> tuple[bool, str]:
    """Whether the result meets its gate, and its report line."""
    name = result["workload"]
    if "above_base_bytes" in result:
        mib = result["above_base_bytes"] / (1 << 20)
        ok = result["above_base_bytes"] <= result["gate_bytes"]
        return ok, f"{'PASS' if ok else 'FAIL'} {name}: peak {mib:.1f} MiB above the base (gate 128 MiB)"
    ms = result["us"] / 1000
    ok = time_information or ms <= result["gate_ms"]
    label = "INFO" if time_information else ("PASS" if ok else "FAIL")
    return ok, f"{label} {name}: {ms:.1f} ms (gate {result['gate_ms']:.0f} ms on the M3 Pro)"


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--hefesto-cli", type=Path, required=True)
    parser.add_argument("--pdk-root", type=Path, default=REPO / ".cache" / "pdks")
    parser.add_argument("--workload", action="append", choices=[w.name for w in WORKLOADS])
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--time-information", action="store_true",
                        help="report the wall times without gating them (machines other than the M3 Pro)")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args(arguments)
    chosen = [w for w in WORKLOADS if not args.workload or w.name in args.workload]
    results, ok = [], True
    for workload in chosen:
        try:
            result = measure(args.hefesto_cli.resolve(), args.pdk_root.resolve(), workload, args.repeat)
        except (RuntimeError, OSError, IndexError) as error:
            print(f"ERROR {error}", file=sys.stderr)
            return 2
        passed, line = verdict(result, args.time_information)
        result["pass"] = passed
        results.append(result)
        ok = ok and passed
        print(line, flush=True)
    if args.json:
        args.json.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

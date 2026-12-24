#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Sign-off checklist workloads (openspec/changes/m13-tapeout-signoff design D14, task 17.1).

  python3 bench/signoff/signoff_bench.py --hefesto-cli build/linux-release/src/cli/hefesto-cli \
      --machine runner --json signoff-bench.json [--structure-mib 2048] [--pdk-root DIR] [--work DIR]
  python3 bench/signoff/signoff_bench.py --gate signoff-bench.json [--summary FILE]

Workloads, each through `hefesto-cli --signoff` on generated inputs (KLayout never runs: the deck items
use a stub `klayout` that copies a generated .lyrdb, P-18):

  structure  the structural pass over a generated GDS of --structure-mib MiB (D14: 2 GiB, Caravel-size):
             MB/s over the whole headless run of the structural items, and the peak RSS against
             64 MiB + 256 bytes per structure and reference
  lyrdb      the import of a 1,000,000-marker .lyrdb by a deck item (the item's duration) and the run's
             peak RSS
  report     report writing with 100,000 markers: the run's time outside its items (results.json,
             results.md, results.xml and latest.json are written after each item and at the end)
  run        orchestration overhead of a run with every structural item: run time minus item time,
             against max(2 % of the run, 1 s)
  drc        the Magic DRC item on the sky130 tile of TAPEOUT-SIGNOFF-09 (wall time recorded; the
             callgrind comparison with Magic needs Magic in the capture image and stays pending)

The gates are in gates.json; --gate checks a result (exit 1 when a gating row missed).
"""
from __future__ import annotations

import argparse
import json
import os
import platform
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
GOLDEN_DRC_TILE = ROOT / "tests/golden/TAPEOUT/TAPEOUT-SIGNOFF-09/input/tt_um_drc_errors.gds"

# ---- GDS records -----------------------------------------------------------------------------


def record(rtype: int, dtype: int, body: bytes = b"") -> bytes:
    return struct.pack(">HBB", len(body) + 4, rtype, dtype) + body


def gds_string(rtype: int, text: str) -> bytes:
    data = text.encode()
    if len(data) % 2:
        data += b"\0"
    return record(rtype, 0x06, data)


UNITS = bytes.fromhex("3e4189374bc6a7ef3944b82fa09b5a54")  # 1e-3 user, 1e-9 m per database unit


def header() -> bytes:
    return (record(0x00, 0x02, struct.pack(">h", 600)) + record(0x01, 0x02, bytes(24)) + gds_string(0x02, "bench")
            + record(0x03, 0x05, UNITS))


def boundary(layer: int, datatype: int, x0: int, y0: int, x1: int, y1: int) -> bytes:
    xy = struct.pack(">10i", x0, y0, x1, y0, x1, y1, x0, y1, x0, y0)
    return (record(0x08, 0x00) + record(0x0D, 0x02, struct.pack(">h", layer))
            + record(0x0E, 0x02, struct.pack(">h", datatype)) + record(0x10, 0x03, xy) + record(0x11, 0x00))


def sref(name: str, x: int, y: int) -> bytes:
    return record(0x0A, 0x00) + gds_string(0x12, name) + record(0x10, 0x03, struct.pack(">2i", x, y)) + record(0x11, 0x00)


def structure(name: str, body: bytes) -> bytes:
    return record(0x05, 0x02, bytes(24)) + gds_string(0x06, name) + body + record(0x07, 0x00)


def write_structure_gds(path: Path, target_bytes: int, top: str = "bench_top") -> dict:
    """A GDS of about `target_bytes`: leaf cells of 4,096 met1 squares each (on the 5 nm grid), placed by
    the top. Identical leaf bodies are joined as bytes, so a 2 GiB file is written in seconds."""
    shapes = b"".join(boundary(68, 20, 10 * (i % 64) * 20, 10 * (i // 64) * 20, 10 * (i % 64) * 20 + 100,
                               10 * (i // 64) * 20 + 100) for i in range(4096))
    leaf_size = len(structure("leaf_00000", shapes))
    leaves = max(1, target_bytes // leaf_size)
    with path.open("wb") as out:
        out.write(header())
        for k in range(leaves):
            out.write(structure(f"leaf_{k:05d}", shapes))
        out.write(structure(top, b"".join(sref(f"leaf_{k:05d}", (k % 64) * 20000, (k // 64) * 20000)
                                          for k in range(leaves))))
        out.write(record(0x04, 0x00))
    return {"structures": leaves + 1, "references": leaves, "shapes": leaves * 4096}


def write_lyrdb(path: Path, markers: int, top: str = "bench_top", rule: str = "M1.a") -> None:
    """A KLayout report database with `markers` box items of one category."""
    with path.open("w", encoding="utf-8") as out:
        out.write('<?xml version="1.0" encoding="utf-8"?>\n<report-database>\n')
        out.write(f"<top-cell>{top}</top-cell><categories><category><name>{rule}</name></category></categories>\n")
        out.write(f"<cells><cell><name>{top}</name></cell></cells>\n<items>\n")
        chunk = []
        for i in range(markers):
            x, y = (i % 1000) * 0.2, (i // 1000) * 0.2
            chunk.append(f"<item><category>'{rule}'</category><cell>{top}</cell><values><value>box: "
                         f"({x:.3f},{y:.3f};{x + 0.1:.3f},{y + 0.1:.3f})</value></values></item>\n")
            if len(chunk) == 10000:
                out.write("".join(chunk))
                chunk = []
        out.write("".join(chunk))
        out.write("</items>\n</report-database>\n")


# ---- runs ------------------------------------------------------------------------------------

STRUCTURAL = ["top-cell", "top-name", "units-origin", "boundary", "cell-names", "zero-area", "off-grid"]


def profile(path: Path, checks: list) -> Path:
    path.write_text(json.dumps({"id": path.stem, "version": 1, "pdk": {"family": "sky130", "variants": ["sky130A"]},
                                "checks": checks}))
    return path


def stub_klayout(path: Path, lyrdb: Path) -> Path:
    """A `klayout` that answers -v and copies `lyrdb` to the report the deck invocation names."""
    path.write_text("#!/bin/sh\n"
                    "if [ \"$1\" = \"-v\" ]; then echo 'KLayout 0.30.0'; exit 0; fi\n"
                    "for a in \"$@\"; do case \"$a\" in report=*) cp \"" + str(lyrdb) + "\" \"${a#report=}\";; esac; done\n")
    path.chmod(path.stat().st_mode | stat.S_IXUSR)
    return path


def fake_pdk(root: Path) -> Path:
    """A PDK root with the technology the PDK store finds and the stub deck file."""
    (root / "sky130A/libs.tech/magic").mkdir(parents=True, exist_ok=True)
    (root / "sky130A/libs.tech/magic/sky130A.tech").write_text("tech\nend\n")
    (root / "sky130A/libs.tech/klayout/drc").mkdir(parents=True, exist_ok=True)
    (root / "sky130A/libs.tech/klayout/drc/bench.drc").write_text("# stub deck\n")
    return root


def run_signoff(cli: Path, gds: Path, prof: Path, out: Path, pdk_root: Path) -> dict:
    """One headless run in a fresh process; returns its wall time, results.json and peak RSS. The deck
    items find the stub `klayout` on PATH (the default executable when signoff.klayout_path is unset)."""
    cmd = [str(cli), f"--pdk-root={pdk_root}", "--signoff", str(gds), "--profile", str(prof), "--out", str(out)]
    env = dict(os.environ)
    # A fresh interpreter per run keeps RUSAGE_CHILDREN to this run.
    probe = [sys.executable, "-c",
             "import resource,subprocess,sys,time,json;t=time.perf_counter();"
             "p=subprocess.run(sys.argv[1:]);w=time.perf_counter()-t;"
             "r=resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss;"
             "print(json.dumps({'rc':p.returncode,'wall':w,'rss':r}))"] + cmd
    done = subprocess.run(probe, capture_output=True, text=True, env=env, check=False)
    stats = json.loads(done.stdout.strip().splitlines()[-1])
    rss = int(stats["rss"]) if sys.platform == "darwin" else int(stats["rss"]) * 1024
    latest = json.loads((out / "latest.json").read_text())
    results = json.loads((out / latest["run_id"] / "results.json").read_text())
    return {"rc": stats["rc"], "wall": stats["wall"], "rss": rss, "results": results}


def item_seconds(results: dict) -> float:
    return sum(i["timing"]["duration_ms"] for i in results["items"]) / 1000.0


def item(results: dict, item_id: str) -> dict:
    return next(i for i in results["items"] if i["id"] == item_id)


def workload_structure(cli: Path, work: Path, pdk: Path, mib: int) -> dict:
    gds = work / "structure.gds"
    counts = write_structure_gds(gds, mib << 20)
    size = gds.stat().st_size
    run = run_signoff(cli, gds, profile(work / "structural.json", [{"id": c} for c in STRUCTURAL]), work / "out-structure",
                      pdk)
    gds.unlink()
    budget = 64 * 2**20 + 256 * (counts["structures"] + counts["references"])
    return {"status": "ok", "bytes": size, "seconds": run["wall"], "mb_per_s": size / 1e6 / run["wall"],
            "peak_rss": run["rss"], "rss_budget": budget, "rss_ratio": run["rss"] / budget, **counts}


def deck_run(cli: Path, work: Path, pdk: Path, markers: int, name: str) -> dict:
    lyrdb = work / f"{name}.lyrdb"
    write_lyrdb(lyrdb, markers)
    gds = work / f"{name}.gds"
    write_structure_gds(gds, 1 << 20)
    bin_dir = work / f"bin-{name}"
    bin_dir.mkdir(exist_ok=True)
    stub_klayout(bin_dir / "klayout", lyrdb)
    os.environ["PATH"] = f"{bin_dir}{os.pathsep}{os.environ['PATH']}"
    checks = [{"id": "top-cell"}, {"id": "klayout:bench", "deck": "libs.tech/klayout/drc/bench.drc"}]
    run = run_signoff(cli, gds, profile(work / f"{name}.json", checks), work / f"out-{name}", pdk)
    os.environ["PATH"] = os.environ["PATH"].split(os.pathsep, 1)[1]
    return run


def workload_lyrdb(cli: Path, work: Path, pdk: Path) -> dict:
    run = deck_run(cli, work, pdk, 1_000_000, "lyrdb")
    deck = item(run["results"], "klayout:bench")
    listed = len(deck["markers"]) + int(deck.get("unlisted_markers", 0))
    return {"status": "ok" if listed == 1_000_000 else "failed", "error": f"{listed} markers imported",
            "seconds": deck["timing"]["duration_ms"] / 1000.0, "peak_rss": run["rss"]}


def workload_report(cli: Path, work: Path, pdk: Path) -> dict:
    run = deck_run(cli, work, pdk, 100_000, "report")
    outside = run["results"]["timing"]["duration_ms"] / 1000.0 - item_seconds(run["results"])
    return {"status": "ok", "seconds": max(outside, 0.0), "run_seconds": run["wall"]}


def workload_run(cli: Path, work: Path, pdk: Path) -> dict:
    gds = work / "run.gds"
    write_structure_gds(gds, 64 << 20)
    run = run_signoff(cli, gds, profile(work / "run.json", [{"id": c} for c in STRUCTURAL]), work / "out-run", pdk)
    total = run["results"]["timing"]["duration_ms"] / 1000.0
    overhead = max(total - item_seconds(run["results"]), 0.0)
    return {"status": "ok", "seconds": overhead, "run_seconds": total,
            "budget_s": max(0.02 * total, 1.0), "within_budget": 1 if overhead <= max(0.02 * total, 1.0) else 0}


def workload_drc(cli: Path, work: Path, pdk_root: Path | None) -> dict:
    if pdk_root is None or not (pdk_root / "sky130A/libs.tech/magic/sky130A.tech").exists():
        return {"status": "skipped", "error": "no pinned sky130A (--pdk-root)"}
    run = run_signoff(cli, GOLDEN_DRC_TILE, profile(work / "drc.json", [{"id": "top-cell"}, {"id": "magic-drc"}]),
                      work / "out-drc", pdk_root)
    return {"status": "ok", "seconds": item(run["results"], "magic-drc")["timing"]["duration_ms"] / 1000.0,
            "run_seconds": run["wall"]}


def bench(args: argparse.Namespace) -> dict:
    work = Path(args.work or tempfile.mkdtemp(prefix="hefesto-signoff-bench-"))
    work.mkdir(parents=True, exist_ok=True)
    pdk = fake_pdk(work / "pdk")
    cli = Path(args.hefesto_cli).resolve()
    jobs = {
        "structure": lambda: workload_structure(cli, work, pdk, args.structure_mib),
        "lyrdb": lambda: workload_lyrdb(cli, work, pdk),
        "report": lambda: workload_report(cli, work, pdk),
        "run": lambda: workload_run(cli, work, pdk),
        "drc": lambda: workload_drc(cli, work, Path(args.pdk_root) if args.pdk_root else None),
    }
    result = {"machine": args.machine, "host": platform.platform(), "workloads": {}}
    for name, job in jobs.items():
        if args.only and name not in args.only:
            continue
        try:
            result["workloads"][name] = job()
        except Exception as error:  # a failed workload is reported, the others still run
            result["workloads"][name] = {"status": "failed", "error": f"{type(error).__name__}: {error}"}
        print(name, json.dumps(result["workloads"][name]), flush=True)
    if not args.work:
        shutil.rmtree(work, ignore_errors=True)
    return result


# ---- gates -----------------------------------------------------------------------------------

OPS = {"<=": lambda a, b: a <= b, ">=": lambda a, b: a >= b}


def check(spec: dict, result: dict | None) -> tuple[str, str]:
    if result is None:
        return "missing", "-"
    if result.get("status") != "ok":
        return result.get("status", "failed"), str(result.get("error", ""))[:120]
    verdict, measured = "pass", []
    for field, op, value in spec["checks"]:
        got = result.get(field)
        ok = isinstance(got, (int, float)) and OPS[op](got, value)
        measured.append(f"{field}={got:.6g}" if isinstance(got, (int, float)) else f"{field}=?")
        verdict = verdict if ok else "miss"
    return verdict, ", ".join(measured)


def gate(result: dict, gates: dict) -> tuple[list[dict], bool]:
    machine = result.get("machine", "runner")
    rows, ok = [], True
    aliases = gates.get("aliases", {})
    for name, spec in gates["workloads"].items():
        verdict, measured = check(spec, result["workloads"].get(aliases.get(name, name)))
        gating = machine in spec.get("machines", [machine])
        ok = ok and (verdict == "pass" or not gating)
        rows.append({"workload": name, "target": spec["target"], "measured": measured, "verdict": verdict,
                     "gating": gating})
    for name, reason in gates.get("pending", {}).items():
        rows.append({"workload": name, "target": reason, "measured": "-", "verdict": "pending", "gating": False})
    return rows, ok


def summary(rows: list[dict], machine: str) -> str:
    lines = [f"## Sign-off checklist performance ({machine})", "", "| Workload | Target | Measured | Verdict |",
             "|---|---|---|---|"]
    for r in rows:
        verdict = r["verdict"] + ("" if r["gating"] or r["verdict"] == "pending" else " (information)")
        lines.append(f"| {r['workload']} | {r['target']} | {r['measured']} | {verdict} |")
    return "\n".join(lines) + "\n"


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--hefesto-cli")
    parser.add_argument("--machine", default="runner")
    parser.add_argument("--json")
    parser.add_argument("--structure-mib", type=int, default=2048)
    parser.add_argument("--pdk-root")
    parser.add_argument("--work")
    parser.add_argument("--only", nargs="*")
    parser.add_argument("--gate")
    parser.add_argument("--gates", default=str(HERE / "gates.json"))
    parser.add_argument("--summary")
    args = parser.parse_args(argv)
    if args.gate:
        result = json.loads(Path(args.gate).read_text())
        rows, ok = gate(result, json.loads(Path(args.gates).read_text()))
        text = summary(rows, result.get("machine", "runner"))
        print(text)
        if args.summary:
            with open(args.summary, "a", encoding="utf-8") as out:
                out.write(text)
        return 0 if ok else 1
    if not args.hefesto_cli:
        parser.error("--hefesto-cli is required to run the workloads")
    result = bench(args)
    if args.json:
        Path(args.json).write_text(json.dumps(result, indent=2) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

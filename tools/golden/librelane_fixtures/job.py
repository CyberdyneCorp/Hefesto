#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The ``librelane-fixtures`` job of golden-capture.yml (openspec/changes/m10-digital-flow task 6.3; Q-DIGITAL-32,
-19, -20, -21; design D2, D16).

CI only (Linux x86_64). LibreLane is never installed or run outside that job, and Hefesto never bundles it
(Q-DIGITAL-9). The job pulls the official LibreLane 3.0.17 image pinned by digest (``pins.toml``
``[tools.librelane]``), installs sky130A from the pinned ciel release into a private PDK root, runs the LibreLane
examples ``spm`` and ``spm-user_project_wrapper`` with ``--manual-pdk`` (no network in the container), prunes each run
to the files Hefesto reads (at most 24 MiB, the removed paths in ``PRUNED.txt``), normalizes timestamps so that a
second run gives the same bytes, and writes the variable catalogue and step lists (``catalogue.py``, run in the
image). The outputs are proposed as a capture PR (gate G1-LL).

Subcommands (run from the repository root):

    job.py image-ref                       # the pinned image reference (name@manifest-list digest)
    job.py fetch-pdk --out DIR             # sky130A from the pinned ciel release, SHA-256 checked
    job.py run --pdk-root DIR --work DIR   # copy the examples out of the image and run them
    job.py prune RUN_DIR DESIGN_DIR OUT    # pruned, normalized fixture of one run (PRUNED.txt)
    job.py sums DIR                        # SHA256SUMS of a tree (the determinism check compares two runs)
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))

from goldenlib.pins import load_pins  # noqa: E402

MAX_RUN_BYTES = 24 * 1024 * 1024
RUN_TAG = "fixture"
CIEL = "https://github.com/fossi-foundation/ciel-releases/releases/download"
KEEP_TOP = ("resolved.json", "flow.log", "warning.log", "error.log")
KEEP_STEP = ("config.json", "state_in.json", "state_out.json", "runtime.txt")
STEP_DIR = re.compile(r"^\d+-")
# Removed, in this order, while a run is over the cap: secondary GDS variants and views Hefesto only attaches,
# then the unpowered netlist, the JSON header, the extracted SPICE and the DEF (spm-user_project_wrapper: the
# final/ GDS, powered netlist and DEF alone are about 30 MB).
CAP_ORDER = ("final/klayout_gds/", "final/mag_gds/", "final/mag/", "final/sdf/", "final/spef/", "final/lib/",
             "final/nl/", "final/json_h/", "final/spice/", "final/def/")
GDS_DATE_RECORDS = (0x0102, 0x0502)  # BGNLIB, BGNSTR: 12 date shorts after the header


def pin() -> dict:
    return load_pins()["tools"]["librelane"]


def image_ref(p: dict | None = None) -> str:
    p = p or pin()
    return f"{p['image']}@{p['image_digest']}"


# --- PDK ---------------------------------------------------------------------------------------------------

def fetch_pdk(out: Path, p: dict | None = None) -> Path:
    """Download, check and unpack the pinned ciel assets into ``out`` (``out/<variant>/...``)."""
    pdk = (p or pin())["pdk"]
    download = out / ".download"
    download.mkdir(parents=True, exist_ok=True)
    for asset in pdk["assets"]:
        target = download / asset["name"]
        if not target.is_file() or _sha256_file(target) != asset["sha256"]:
            urllib.request.urlretrieve(f"{CIEL}/{pdk['release']}/{asset['name']}", target)  # noqa: S310
        if _sha256_file(target) != asset["sha256"]:
            raise SystemExit(f"{asset['name']}: SHA-256 differs from pins.toml")
        subprocess.run(["tar", "--zstd", "-xf", str(target), "-C", str(out)], check=True)
    # open_pdks names the flow configuration folder libs.tech/openlane before 2025 and libs.tech/librelane after.
    tech = out / pdk["variant"] / "libs.tech"
    if not any((tech / folder / "config.tcl").is_file() for folder in ("librelane", "openlane")):
        raise SystemExit(f"{tech}: no librelane/ or openlane/ config.tcl; the ciel release has no flow configuration")
    shutil.rmtree(download)
    return out / pdk["variant"]


def _sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


# --- running the examples in the image ----------------------------------------------------------------------

def _docker(args: list[str], *, check: bool = True) -> subprocess.CompletedProcess:
    print("+ docker " + " ".join(args), flush=True)
    return subprocess.run(["docker", *args], check=check)


def _user() -> list[str]:
    """The image's own user (root, whose Nix profile the tools come from) with a fixed zone and locale; the job
    hands the files back to the runner user afterwards (``chown`` in golden-capture.yml)."""
    return ["-e", "TZ=UTC", "-e", "LC_ALL=C.UTF-8"]


COPY_EXAMPLE = ("import shutil, sys, os, librelane.common as c; "
                "shutil.copytree(os.path.join(c.get_librelane_root(), 'examples', sys.argv[1]), sys.argv[2])")


def run_examples(pdk_root: Path, work: Path, p: dict | None = None) -> dict[str, int]:
    """Copy each example out of the image and run the Classic flow on it; the exit status per example."""
    p = p or pin()
    ref, pdk = image_ref(p), p["pdk"]
    work.mkdir(parents=True, exist_ok=True)
    statuses = {}
    for example in p["examples"]:
        _docker(["run", "--rm", "--network=none", *_user(), "-v", f"{work.resolve()}:/work", ref,
                 "python3", "-c", COPY_EXAMPLE, example, f"/work/{example}"])
        config = next(f for f in ("config.yaml", "config.json") if (work / example / f).is_file())
        done = _docker(["run", "--rm", "--network=none", *_user(), "-v", f"{(work / example).resolve()}:/design",
                        "-v", f"{pdk_root.resolve()}:/pdk:ro", ref, "librelane", "--manual-pdk", "--pdk-root", "/pdk",
                        "--pdk", pdk["variant"], "--scl", pdk["scl"], "--run-tag", RUN_TAG, "--hide-progress-bar",
                        f"/design/{config}"], check=False)
        statuses[example] = done.returncode
    return statuses


# --- pruning and normalization ------------------------------------------------------------------------------

def keep(rel: str) -> bool:
    """Whether a run-relative path is one Hefesto reads (digital-flow-run "Run directory layout")."""
    parts = rel.split("/")
    if rel.endswith(".odb") or "/odb/" in f"/{rel}":
        return False
    if len(parts) == 1:
        return parts[0] in KEEP_TOP
    if parts[0] == "final":
        return True
    if STEP_DIR.match(parts[0]):
        if len(parts) == 2:
            return parts[1] in KEEP_STEP or parts[1].endswith(".log")
        return parts[1] == "reports"
    return False


# Every text file: calendar dates and the date fields of SPEF and Liberty headers.
_DATE_MASKS = (
    (re.compile(rb"\d{4}-\d{2}-\d{2}[ T]\d{2}:\d{2}:\d{2}(?:\.\d+)?(?:Z|[+-]\d{2}:?\d{2})?"), b"1970-01-01 00:00:00"),
    (re.compile(rb"\b(?:Mon|Tue|Wed|Thu|Fri|Sat|Sun) (?:Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec) +\d+ "
                rb"\d{2}:\d{2}:\d{2}(?: [A-Z]{3,4})? \d{4}\b"), b"Thu Jan  1 00:00:00 1970"),
    (re.compile(rb'(\*DATE ")[^"]*(")'), rb"\1<date>\2"),
    (re.compile(rb'(\bdate *: *")[^"]*(")'), rb"\1<date>\2"),
    # Scratch files of the tools (yosys-abc-XXXXXX, tempfile names, <run>/tmp/<uuid>.lib), named anew on every run.
    (re.compile(rb"/tmp/[A-Za-z0-9_.-]+"), b"/tmp/<tmp>"),
)
# Logs only: clock times, durations and memory figures, which change from run to run.
_LOG_MASKS = (
    (re.compile(rb"\b\d{1,3}:\d{2}:\d{2}(?:\.\d+)?\b"), b"00:00:00"),
    (re.compile(rb"(?i)\b(cpu time|elapsed time|elapsed|runtime|wall time)( *[=:] *)[\d.]+ ?(?:s|sec|seconds|ms)?(?![\w.])"),
     rb"\1\2<t>"),
    (re.compile(rb"(?i)\b(peak memory|memory|mem|rss|peak|alloced)( *[=:]? *)[\d.]+ ?(?:\((?:[kmg]i?b)\)|[kmg]i?b|[kmg]\b)"),
     rb"\1\2<m>"),
    (re.compile(rb"(?i)\b(walltime|cpu|elab|cvt|bld)( *[=:]? *)[\d.]+(?: ?s\b)?"), rb"\1\2<t>"),
)
# Executor-thread suffixes of scratch file names (removed files listed in PRUNED.txt).
_THREAD_NAME = re.compile(r"ThreadPoolExecutor-\d+_\d+")
_SCRATCH_UUID = re.compile(r"(^|/)tmp/[0-9a-f]{32}")


def stable_name(rel: str) -> str:
    """A removed path as PRUNED.txt lists it: executor-thread suffixes and the run's tmp/<uuid> names masked."""
    return _SCRATCH_UUID.sub(r"\1tmp/<uuid>", _THREAD_NAME.sub("ThreadPoolExecutor-N", rel))


TEXT_SUFFIXES = (".log", ".rpt", ".txt", ".spef", ".lib", ".sdf", ".def", ".v", ".vh", ".lef", ".mag", ".spice",
                 ".csv", ".drc", ".tcl", ".sdc", ".json", ".lyrdb", ".yaml")


def normalize_text(data: bytes, log: bool = False) -> bytes:
    for pattern, replacement in _DATE_MASKS + (_LOG_MASKS if log else ()):
        data = pattern.sub(replacement, data)
    return data


def normalize_gds(data: bytes) -> bytes:
    """Zero the BGNLIB/BGNSTR dates of a GDS stream (the only time-dependent bytes of a flow's GDS)."""
    out, offset = bytearray(data), 0
    while offset + 4 <= len(data):
        length, rtype = struct.unpack(">HH", data[offset:offset + 4])
        if length < 4:
            break
        if rtype in GDS_DATE_RECORDS and length >= 28:
            out[offset + 4:offset + 28] = bytes(24)
        offset += length
    return bytes(out)


def normalize(rel: str, data: bytes) -> bytes:
    if rel.endswith(".gds"):
        return normalize_gds(data)
    if rel.endswith("runtime.txt"):
        return b"0:00:00.000\n"
    if rel.endswith(".mag"):
        data = re.sub(rb"(?m)^timestamp \d+$", b"timestamp 0", data)
    if rel.endswith(TEXT_SUFFIXES) and b"\0" not in data[:8192]:
        return normalize_text(data, log=rel.endswith(".log"))
    return data


def _files(root: Path) -> list[str]:
    return sorted(str(p.relative_to(root)).replace(os.sep, "/") for p in root.rglob("*")
                  if p.is_file() and not p.is_symlink())


def plan_prune(sizes: dict[str, int], cap: int = MAX_RUN_BYTES) -> tuple[list[str], list[str], list[str]]:
    """(kept, removed by rule, removed for the cap) for a run's ``{relative path: size}``."""
    kept = [rel for rel in sorted(sizes) if keep(rel)]
    by_rule = [rel for rel in sorted(sizes) if not keep(rel)]
    for_cap: list[str] = []
    total = sum(sizes[r] for r in kept)
    for prefix in CAP_ORDER:
        if total <= cap:
            break
        for rel in [r for r in kept if r.startswith(prefix)]:
            kept.remove(rel)
            for_cap.append(rel)
            total -= sizes[rel]
    # Last resort: the largest step logs and reports (final/ and the step JSON files stay).
    for rel in sorted((r for r in kept if STEP_DIR.match(r) and r.split("/")[-1] not in KEEP_STEP),
                      key=lambda r: (-sizes[r], r)):
        if total <= cap:
            break
        kept.remove(rel)
        for_cap.append(rel)
        total -= sizes[rel]
    if total > cap:
        largest = sorted(kept, key=lambda r: -sizes[r])[:25]
        raise SystemExit(f"pruned run is {total} bytes, over the {cap}-byte cap; largest kept files:\n"
                         + "\n".join(f"  {sizes[r]:>12} {r}" for r in largest))
    return kept, by_rule, sorted(for_cap)


def prune(run_dir: Path, design_dir: Path, out: Path, cap: int = MAX_RUN_BYTES) -> dict:
    """Write ``out/<design inputs>`` and ``out/runs/<tag>/<kept files>`` normalized, with ``PRUNED.txt``."""
    sizes = {rel: (run_dir / rel).stat().st_size for rel in _files(run_dir)}
    kept, by_rule, for_cap = plan_prune(sizes, cap)
    target = out / "runs" / RUN_TAG
    normalized = []
    for rel in kept:
        data = (run_dir / rel).read_bytes()
        fixed = normalize(rel, data)
        if fixed != data:
            normalized.append(rel)
        (target / rel).parent.mkdir(parents=True, exist_ok=True)
        (target / rel).write_bytes(fixed)
    for rel in _files(design_dir):
        if rel.split("/")[0] != "runs":
            (out / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(design_dir / rel, out / rel)
    lines = ["# Pruned LibreLane run (tools/golden/librelane_fixtures/job.py; openspec/changes/m10-digital-flow "
             "task 6.3).", f"# Run tag {RUN_TAG}; kept {len(kept)} files, {sum(sizes[r] for r in kept)} bytes "
             f"(cap {cap}).", "", "## removed: not read by Hefesto (odb, intermediate step views, scratch files)",
             *sorted({stable_name(r) for r in by_rule}), "",
             "## removed: over the size cap", *for_cap, "",
             "## normalized: timestamps, durations and memory figures masked; GDS dates zeroed", *normalized, ""]
    (target / "PRUNED.txt").write_text("\n".join(lines), encoding="utf-8")
    return {"kept": len(kept), "bytes": sum(sizes[r] for r in kept), "removed": len(by_rule) + len(for_cap)}


def sums(root: Path) -> str:
    return "".join(f"{_sha256_file(root / rel)}  {rel}\n" for rel in _files(root))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("image-ref")
    fetch = sub.add_parser("fetch-pdk")
    fetch.add_argument("--out", type=Path, required=True)
    run = sub.add_parser("run")
    run.add_argument("--pdk-root", type=Path, required=True)
    run.add_argument("--work", type=Path, required=True)
    pr = sub.add_parser("prune")
    pr.add_argument("run_dir", type=Path)
    pr.add_argument("design_dir", type=Path)
    pr.add_argument("out", type=Path)
    sm = sub.add_parser("sums")
    sm.add_argument("root", type=Path)
    args = parser.parse_args(argv)
    if args.command == "image-ref":
        print(image_ref())
    elif args.command == "fetch-pdk":
        print(fetch_pdk(args.out))
    elif args.command == "run":
        statuses = run_examples(args.pdk_root, args.work)
        print(json.dumps(statuses, indent=2))
        return 1 if any(statuses.values()) else 0
    elif args.command == "prune":
        print(json.dumps(prune(args.run_dir, args.design_dir, args.out)))
    else:
        sys.stdout.write(sums(args.root))
    return 0


if __name__ == "__main__":
    sys.exit(main())

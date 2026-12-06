#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Stage the files of a Hefesto package from packaging/common/manifest.toml.

m13-operations design D17 (task 16.1). Copies the executables of a build tree
and the assets and licences of the source tree into a fresh staging folder:

    <out>/bin/<executable>
    <out>/assets/<dest>/...
    <out>/licenses/<file>
    <out>/stage-manifest.json

Nothing outside the manifest is copied, symbolic links are refused, and the
staging folder must not exist yet. stage-manifest.json lists every staged
file (path, size, SHA-256) and the optional entries that were skipped.

Usage:
    stage.py --source <repo> --build <build dir> --out <staging dir>
             [--manifest <manifest.toml>] [--strict] [--skip-executable NAME]...

Exits 1 when a required entry is missing (or an optional one with --strict).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import sys
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

SCHEMA = "hefesto-stage/1"
DEFAULT_MANIFEST = Path(__file__).resolve().parent / "manifest.toml"


class StageError(Exception):
    """A manifest entry that cannot be staged."""


@dataclass(frozen=True)
class Entry:
    """One file or folder to copy: where from, where to, and whether it may be absent."""

    origin: Path
    dest: Path
    optional: bool
    label: str


@dataclass
class Plan:
    entries: list[Entry] = field(default_factory=list)
    builtin: list[str] = field(default_factory=list)


def _entry(base: Path, rel: str, dest: Path, spec: dict, label: str) -> Entry:
    return Entry(base / rel, dest, bool(spec.get("optional", False)), label)


def read_plan(manifest: Path, source: Path, build: Path, skip: set[str]) -> Plan:
    """Turn the manifest into copy entries; refuses an unknown schema."""
    data = tomllib.loads(manifest.read_text(encoding="utf-8"))
    if data.get("schema") != SCHEMA:
        raise StageError(f"{manifest}: schema must be {SCHEMA!r}")
    plan = Plan()
    for exe in data.get("executable", []):
        if exe["name"] not in skip:
            plan.entries.append(_entry(build, exe["build_path"], Path("bin") / exe["name"], exe, exe["name"]))
    for tech in data.get("technology", []):
        if tech.get("builtin"):
            plan.builtin.append(tech["name"])
            continue
        dest = Path("assets") / "technologies" / Path(tech["source"]).name
        plan.entries.append(_entry(source, tech["source"], dest, tech, tech["name"]))
    for asset in data.get("asset", []):
        plan.entries.append(_entry(source, asset["source"], Path("assets") / asset["dest"], asset, asset["source"]))
    for lic in data.get("licence", []):
        plan.entries.append(_entry(source, lic["source"], Path("licenses") / Path(lic["source"]).name, lic, lic["source"]))
    return plan


def _refuse_links(path: Path) -> None:
    if path.is_symlink():
        raise StageError(f"{path}: symbolic links are not staged")
    if path.is_dir():
        for child in path.rglob("*"):
            if child.is_symlink():
                raise StageError(f"{child}: symbolic links are not staged")


def _copy(entry: Entry, out: Path) -> None:
    target = out / entry.dest
    target.parent.mkdir(parents=True, exist_ok=True)
    if entry.origin.is_dir():
        shutil.copytree(entry.origin, target, symlinks=True)
    else:
        shutil.copy2(entry.origin, target)


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def list_files(out: Path) -> list[dict]:
    """Every regular file under `out`, sorted, with size and SHA-256."""
    files = []
    for path in sorted(p for p in out.rglob("*") if p.is_file()):
        rel = path.relative_to(out).as_posix()
        if rel != "stage-manifest.json":
            files.append({"path": rel, "size": path.stat().st_size, "sha256": _sha256(path)})
    return files


def stage(plan: Plan, out: Path, strict: bool) -> dict:
    """Copy the plan into `out` (which must not exist) and write stage-manifest.json."""
    if out.exists():
        raise StageError(f"{out}: the staging folder already exists")
    missing = [e for e in plan.entries if not e.origin.exists()]
    required = [e.label for e in missing if strict or not e.optional]
    if required:
        raise StageError("missing manifest entries: " + ", ".join(required))
    present = [e for e in plan.entries if e.origin.exists()]
    for entry in present:
        _refuse_links(entry.origin)
    out.mkdir(parents=True)
    for entry in present:
        _copy(entry, out)
    record = {
        "schema": SCHEMA,
        "builtin_technologies": plan.builtin,
        "skipped_optional": [e.label for e in missing],
        "files": list_files(out),
    }
    (out / "stage-manifest.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    return record


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument("--strict", action="store_true", help="optional entries must exist too")
    parser.add_argument("--skip-executable", action="append", default=[], metavar="NAME")
    args = parser.parse_args(argv)
    try:
        plan = read_plan(args.manifest, args.source, args.build, set(args.skip_executable))
        record = stage(plan, args.out, args.strict)
    except (StageError, KeyError, tomllib.TOMLDecodeError) as err:
        print(f"stage.py: {err}", file=sys.stderr)
        return 1
    for label in record["skipped_optional"]:
        print(f"stage.py: optional entry not present yet, skipped: {label}")
    print(f"stage.py: staged {len(record['files'])} files into {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

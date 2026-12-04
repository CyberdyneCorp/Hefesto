# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Fetch the ``[pdk_scripts.*]`` pins of pins.toml into the capture image (m13-tapeout-fill task 4.1).

Run by the Containerfile at image build time (the only step with network access)::

    python3 fetch_pdk_scripts.py PINS_TOML [NAME...]

For each section (all of them, or the NAMEs given): a shallow, blob-filtered fetch of ``commit`` from
``repo``, a sparse checkout of ``paths`` (files or directories), a check that HEAD is exactly ``commit``
and that every file named in ``sha256`` has that SHA-256, then a copy of the checked-out paths, with
their repository-relative layout, under ``install``. ``install`` then holds ``PIN`` (the repository and
commit, one per line) and nothing else. Any mismatch stops the build.
"""
from __future__ import annotations

import hashlib
import shutil
import subprocess
import sys
import tempfile
import tomllib
from pathlib import Path


class FetchError(RuntimeError):
    """A pinned script could not be fetched or did not verify."""


def git(*args: str, cwd: Path) -> str:
    proc = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        raise FetchError(f"git {' '.join(args)}: {proc.stderr.strip()}")
    return proc.stdout.strip()


def checkout(pin: dict, work: Path) -> None:
    """``pin``'s commit checked out sparsely in ``work`` (only ``paths``), HEAD verified."""
    git("init", "-q", cwd=work)
    git("remote", "add", "origin", pin["repo"], cwd=work)
    git("sparse-checkout", "set", "--no-cone", *(f"/{p}" for p in pin["paths"]), cwd=work)
    git("fetch", "-q", "--depth", "1", "--filter=blob:none", "origin", pin["commit"], cwd=work)
    git("-c", "advice.detachedHead=false", "checkout", "-q", pin["commit"], cwd=work)
    head = git("rev-parse", "HEAD", cwd=work)
    if head != pin["commit"]:
        raise FetchError(f"{pin['repo']}: HEAD is {head}, pinned {pin['commit']}")


def verify(pin: dict, work: Path) -> None:
    """Every path exists and every file of ``sha256`` has its pinned hash."""
    for rel in pin["paths"]:
        if not (work / rel).exists():
            raise FetchError(f"{pin['repo']}@{pin['commit'][:8]}: {rel} is missing")
    for rel, expected in pin.get("sha256", {}).items():
        actual = hashlib.sha256((work / rel).read_bytes()).hexdigest()
        if actual != expected:
            raise FetchError(f"{rel}: SHA-256 {actual}, pinned {expected}")


def install(pin: dict, work: Path) -> Path:
    target = Path(pin["install"])
    if target.exists():
        shutil.rmtree(target)
    for rel in pin["paths"]:
        source, dest = work / rel, target / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        if source.is_dir():
            shutil.copytree(source, dest)
        else:
            shutil.copy2(source, dest)
    (target / "PIN").write_text(f"{pin['repo']}\n{pin['commit']}\n", encoding="utf-8")
    return target


def fetch(name: str, pin: dict) -> Path:
    with tempfile.TemporaryDirectory(prefix=f"pdk-scripts-{name}-") as tmp:
        work = Path(tmp)
        checkout(pin, work)
        verify(pin, work)
        return install(pin, work)


def main(argv: list[str]) -> int:
    if not argv:
        print(__doc__, file=sys.stderr)
        return 2
    sections = tomllib.loads(Path(argv[0]).read_text(encoding="utf-8")).get("pdk_scripts", {})
    names = argv[1:] or sorted(sections)
    try:
        for name in names:
            target = fetch(name, sections[name])
            print(f"pdk_scripts.{name}: {sections[name]['commit']} -> {target}")
    except (FetchError, KeyError, OSError) as error:
        print(f"fetch_pdk_scripts: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

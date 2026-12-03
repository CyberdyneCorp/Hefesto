# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Fetches the pinned inputs of the ``signoff-ref`` capture (m13-tapeout-signoff design D12, task 6.2).

CI only (the ``signoff-ref`` job of ``golden-capture.yml``, on the runner, before the image runs with
``--network=none``). Everything comes from ``tools/golden/pins.toml`` ``[signoff_ref.*]``:

* ``repos``: the program prechecks (tt-support-tools, mpw_precheck, gf180mcu-precheck, Apache-2.0), fetched at
  their full commit and verified, into ``<out>/repos/<name>``. They are references only (design D2).
* ``pdk``: the ciel release archive ``common.tar.zst`` of each PDK version the TAPEOUT inventory pins, checked
  against its SHA-256; only the ``libs.tech`` subtrees the steps read (KLayout decks and ``.lyp``, Magic
  ``.magicrc`` and tech, netgen setup) are unpacked into ``<out>/pdk/<variant>/``.
* ``python``: the pure-Python and cp313 wheels the precheck scripts import (click, PyYAML), checked against
  their SHA-256 and unpacked into ``<out>/py`` (a wheel is a zip of importable files).

``<out>/manifest.json`` records what was fetched; ``run.py`` copies it into every case's provenance.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

from goldenlib.pins import load_pins  # noqa: E402


def git(*args: str, cwd: Path | None = None) -> str:
    return subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True, text=True).stdout.strip()


def fetch_repo(name: str, pin: dict, out: Path) -> dict:
    target = out / "repos" / name
    git("init", "-q", str(target))
    git("remote", "add", "origin", pin["repo"], cwd=target)
    git("fetch", "-q", "--depth", "1", "origin", pin["commit"], cwd=target)
    git("-c", "advice.detachedHead=false", "checkout", "-q", pin["commit"], cwd=target)
    head = git("rev-parse", "HEAD", cwd=target)
    if head != pin["commit"]:
        raise SystemExit(f"{name}: HEAD {head} is not the pin {pin['commit']}")
    return {"repo": pin["repo"], "commit": head, "licence": pin["licence"]}


def download(url: str, sha256: str, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256()
    with urllib.request.urlopen(url, timeout=600) as response, path.open("wb") as f:
        while chunk := response.read(1 << 20):
            digest.update(chunk)
            f.write(chunk)
    if digest.hexdigest() != sha256:
        raise SystemExit(f"{url}: SHA-256 {digest.hexdigest()} is not the pin {sha256}")


def fetch_pdk(variant: str, pin: dict, out: Path) -> dict:
    archive = out / "downloads" / f"{variant}-common.tar.zst"
    download(pin["url"], pin["sha256"], archive)
    (out / "pdk").mkdir(parents=True, exist_ok=True)
    unpack = f"zstd -dc '{archive}' | tar -x -C '{out / 'pdk'}' " + " ".join(f"'{p}'" for p in pin["paths"])
    subprocess.run(["bash", "-o", "pipefail", "-c", unpack], check=True)
    archive.unlink()
    return {"release": pin["release"], "url": pin["url"], "sha256": pin["sha256"], "paths": pin["paths"]}


def fetch_wheel(name: str, pin: dict, out: Path) -> dict:
    wheel = out / "downloads" / pin["url"].rsplit("/", 1)[1]
    download(pin["url"], pin["sha256"], wheel)
    with zipfile.ZipFile(wheel) as archive:
        archive.extractall(out / "py")
    wheel.unlink()
    return {"version": pin["version"], "url": pin["url"], "sha256": pin["sha256"]}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args(argv)
    pins = load_pins()["signoff_ref"]
    out = args.out.resolve()
    manifest = {
        "repos": {name: fetch_repo(name, pin, out) for name, pin in sorted(pins["repos"].items())},
        "pdk": {variant: fetch_pdk(variant, pin, out) for variant, pin in sorted(pins["pdk"].items())},
        "python": {name: fetch_wheel(name, pin, out) for name, pin in sorted(pins["python"].items())},
    }
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(manifest, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())

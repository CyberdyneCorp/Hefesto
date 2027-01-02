#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Build the pinned ohmic program (tests/lvs_cross_check/ohmic-pin.json).

capability hefesto-build-and-distribution "Dependency policy": exact commit, its lock
file unchanged, a pinned toolchain, and every package fetched before an offline build.
The normal Hefesto build does not need this script or Rust.

Usage:
    build_ohmic.py --out build/ohmic                 # fetch what is missing, then build
    build_ohmic.py --out build/ohmic --offline       # only from the cache
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PIN = ROOT / "tests" / "lvs_cross_check" / "ohmic-pin.json"
CACHE = ROOT / ".cache" / "ohmic"


class BuildError(Exception):
    pass


def run(*args: str, cwd: Path | None = None, env: dict[str, str] | None = None) -> str:
    try:
        return subprocess.run(args, cwd=cwd, env=env, check=True, stdout=subprocess.PIPE, text=True).stdout.strip()
    except FileNotFoundError as error:
        raise BuildError(f"{args[0]} is not installed") from error
    except subprocess.CalledProcessError as error:
        raise BuildError(f"{' '.join(args)}: exit code {error.returncode}") from error


def fetch_source(pin: dict[str, str], source: Path, offline: bool) -> None:
    if not (source / ".git").is_dir():
        if offline:
            raise BuildError(f"no source of ohmic in {source}; run without --offline first")
        source.mkdir(parents=True, exist_ok=True)
        run("git", "init", "--quiet", cwd=source)
    known = subprocess.run(["git", "cat-file", "-e", f"{pin['commit']}^{{commit}}"], cwd=source,
                           stderr=subprocess.DEVNULL, check=False).returncode == 0
    if not known:
        if offline:
            raise BuildError(f"commit {pin['commit']} is not in the cache")
        run("git", "fetch", "--quiet", "--depth=1", pin["repo"], pin["commit"], cwd=source)
    run("git", "checkout", "--quiet", "--force", "--detach", pin["commit"], cwd=source)


def check_source(pin: dict[str, str], source: Path) -> None:
    """The commit's hash covers every tracked file, so a changed tree is one that git reports."""
    head = run("git", "rev-parse", "HEAD", cwd=source)
    if head != pin["commit"]:
        raise BuildError(f"the source is at {head}, the pin names {pin['commit']}")
    changed = run("git", "status", "--porcelain", cwd=source)
    if changed:
        raise BuildError(f"the source differs from its commit: {changed.splitlines()[0].strip()}")
    digest = hashlib.sha256((source / "Cargo.lock").read_bytes()).hexdigest()
    if digest != pin["cargo_lock_sha256"]:
        raise BuildError(f"Cargo.lock has sha256 {digest}, the pin names {pin['cargo_lock_sha256']}")


def toolchain_env(pin: dict[str, str], offline: bool) -> dict[str, str]:
    """An environment whose rustc is the pinned one: the active one when it fits, else rustup's."""
    def version(env: dict[str, str]) -> str:
        return run("rustc", "--version", env=env).split()[1]

    env = dict(os.environ)
    if shutil.which("rustc") and version(env) == pin["rust"]:
        return env
    if not shutil.which("rustup"):
        raise BuildError(f"rustc {pin['rust']} is needed, and rustup is not installed")
    if not offline:
        run("rustup", "toolchain", "install", pin["rust"], "--profile", "minimal", "--no-self-update")
    env["RUSTUP_TOOLCHAIN"] = pin["rust"]
    if version(env) != pin["rust"]:
        raise BuildError(f"rustup does not give rustc {pin['rust']}")
    return env


def build(pin: dict[str, str], cache: Path, out: Path, offline: bool) -> Path:
    source = cache / "src"
    fetch_source(pin, source, offline)
    check_source(pin, source)
    env = toolchain_env(pin, offline)
    env["CARGO_TARGET_DIR"] = str(cache / "target")
    if not offline:
        run("cargo", "fetch", "--locked", cwd=source, env=env)
    run("cargo", "build", "--release", "--locked", "--offline", "-p", pin["package"], cwd=source, env=env)
    out.mkdir(parents=True, exist_ok=True)
    program = Path(shutil.copy2(cache / "target" / "release" / "ohmic", out / "ohmic"))
    found = run(str(program), "--version").split()[-1]
    if found != pin["release"]:
        raise BuildError(f"the program is version {found}, the pin names {pin['release']}")
    return program


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--cache", type=Path, default=CACHE)
    parser.add_argument("--offline", action="store_true")
    args = parser.parse_args(argv)
    try:
        print(build(json.loads(PIN.read_text(encoding="utf-8")), args.cache.resolve(), args.out.resolve(), args.offline))
    except BuildError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

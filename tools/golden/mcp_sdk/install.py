# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Fetch the pinned MCP Python SDK wheel and check its SHA-256 (the ``mcp-sdk`` CI job only).

Usage: python3 tools/golden/mcp_sdk/install.py --dest DIR   (prints the wheel's path)

The pin is ``[tools.mcp-python-sdk]`` in ``tools/golden/pins.toml`` (``version``, ``url``, ``sha256``).
The job then runs ``pip install <wheel>`` in a virtual environment. Never run on a developer machine:
the SDK is a CI-only client (design D2, Q-AGENT-30).
"""
from __future__ import annotations

import argparse
import hashlib
import sys
import tomllib
import urllib.request
from pathlib import Path

PINS = Path(__file__).resolve().parents[1] / "pins.toml"
KEY = "mcp-python-sdk"


def pin(pins_path: Path = PINS) -> dict:
    with pins_path.open("rb") as handle:
        return tomllib.load(handle)["tools"][KEY]


def wheel_name(entry: dict) -> str:
    return entry["url"].rsplit("/", 1)[1]


def verify(data: bytes, entry: dict) -> None:
    digest = hashlib.sha256(data).hexdigest()
    if digest != entry["sha256"]:
        raise SystemExit(f"install.py: {wheel_name(entry)} has SHA-256 {digest}, pinned {entry['sha256']}")


def fetch(entry: dict, dest: Path) -> Path:
    with urllib.request.urlopen(entry["url"], timeout=120) as response:  # noqa: S310 (pinned https URL)
        data = response.read()
    verify(data, entry)
    dest.mkdir(parents=True, exist_ok=True)
    target = dest / wheel_name(entry)
    target.write_bytes(data)
    return target


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--dest", type=Path, required=True)
    args = parser.parse_args(argv)
    print(fetch(pin(), args.dest))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

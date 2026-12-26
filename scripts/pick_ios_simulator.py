#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Print the UDID of an available iPad simulator, else of any available iOS simulator.

CI's iPadOS simulator probe (.github/workflows/ci.yml, tests/ios/digital_probe.cpp) runs on the
device this picks: an iPad of the newest iOS runtime that has one, a booted device first. Exits 1
when no iOS simulator is available.
"""

from __future__ import annotations

import json
import subprocess
import sys


def runtime_version(runtime: str) -> tuple[int, ...]:
    """(18, 6) for com.apple.CoreSimulator.SimRuntime.iOS-18-6; () for other platforms."""
    prefix = "com.apple.CoreSimulator.SimRuntime.iOS-"
    if not runtime.startswith(prefix):
        return ()
    try:
        return tuple(int(p) for p in runtime[len(prefix):].split("-"))
    except ValueError:
        return ()


def pick(devices: dict[str, list[dict]]) -> str | None:
    candidates = []
    for runtime, entries in devices.items():
        version = runtime_version(runtime)
        if not version:
            continue
        for d in entries:
            if not d.get("isAvailable", False):
                continue
            ipad = "iPad" in d.get("name", "")
            booted = d.get("state") == "Booted"
            candidates.append(((ipad, version, booted), d["udid"]))
    if not candidates:
        return None
    return max(candidates)[1]


def main() -> int:
    listing = subprocess.run(["xcrun", "simctl", "list", "devices", "available", "-j"],
                             check=True, capture_output=True, text=True).stdout
    udid = pick(json.loads(listing).get("devices", {}))
    if udid is None:
        print("no available iOS simulator", file=sys.stderr)
        return 1
    print(udid)
    return 0


if __name__ == "__main__":
    sys.exit(main())

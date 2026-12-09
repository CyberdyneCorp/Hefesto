#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Seal ring DRC cleanliness against the PDK's KLayout deck (openspec/changes/m13-tapeout-sealring task 2.7,
design D12, Q-TAPEOUT-43; capability tapeout-seal-ring "Seal ring DRC cleanliness").

The PDK's KLayout DRC deck runs on the reference generator's ring and on Hefesto's ring for the same inputs
(inside the golden capture image only: KLayout is never run by Hefesto, decision P-18). This script compares the
two report databases: Hefesto's ring may report no rule the reference ring does not. A rule the reference also
reports is allowed with any count (the reference ring is the bar, not zero: design R5).

Inputs are KLayout ``.lyrdb`` files, or the ``rules_<pdk>.txt`` lists of TAPEOUT-SEAL-14 (one ``<rule> <count>``
line per rule, written by its ``lyrdb_rules.py``).

Usage: sealring_validate.py --pdk <name> --reference <file> --hefesto <file> [--pdk ... --reference ... ...]
  Prints one line per PDK (``PASS <pdk>`` or ``FAIL <pdk>: rules only Hefesto's ring reports: <rule>, ...``) and
  exits 1 when any PDK fails, 2 on unreadable input.
"""
from __future__ import annotations

import argparse
import collections
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def read_rules(path: Path) -> dict[str, int]:
    """Rule name -> item count, from a .lyrdb report or a rules_<pdk>.txt list."""
    if path.suffix == ".lyrdb":
        root = ET.parse(path).getroot()
        counts = collections.Counter(item.findtext("category", "").strip("'") for item in root.iter("item"))
        return dict(counts)
    rules: dict[str, int] = {}
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip():
            continue
        name, _, count = line.rpartition(" ")
        if not name or not count.isdigit():
            raise ValueError(f"{path}:{number}: expected '<rule> <count>', got {line!r}")
        rules[name] = int(count)
    return rules


def extra_rules(reference: dict[str, int], hefesto: dict[str, int]) -> list[str]:
    """The rules Hefesto's ring reports and the reference ring does not, sorted."""
    return sorted(rule for rule, count in hefesto.items() if count > 0 and reference.get(rule, 0) == 0)


def validate(pdk: str, reference: Path, hefesto: Path) -> tuple[bool, str]:
    extra = extra_rules(read_rules(reference), read_rules(hefesto))
    if extra:
        return False, f"FAIL {pdk}: rules only Hefesto's ring reports: {', '.join(extra)}"
    return True, f"PASS {pdk}"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--pdk", action="append", required=True)
    parser.add_argument("--reference", action="append", required=True, type=Path)
    parser.add_argument("--hefesto", action="append", required=True, type=Path)
    args = parser.parse_args(argv)
    if not len(args.pdk) == len(args.reference) == len(args.hefesto):
        parser.error("give one --reference and one --hefesto per --pdk")
    ok = True
    for pdk, reference, hefesto in zip(args.pdk, args.reference, args.hefesto):
        try:
            passed, line = validate(pdk, reference, hefesto)
        except (OSError, ValueError, ET.ParseError) as error:
            print(f"ERROR {pdk}: {error}", file=sys.stderr)
            return 2
        print(line)
        ok = ok and passed
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

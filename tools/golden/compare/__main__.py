# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Compare two files with a golden comparator.

Usage (from tools/golden):
    python3 -m compare EXPECTED ACTUAL [--comparator NAME] [--mask NAME]... [--display gds-records]
    python3 -m compare --self-test

--self-test runs the plot comparators (ps-text, pnm-image, svg-shape; m10-plot-route task 2.3) on
hand-made pairs (identical, one byte off, one pixel off, different size) and checks each verdict.
It also runs the density comparators (density-text, density-json; m13-tapeout-fill task 4.3) on theirs.

Exit status: 0 equivalent (self-test passed), 1 different (self-test failed), 2 usage error.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

from . import COMPARATORS, DISPLAYS, compare_bytes

_PS = (b"%!PS-Adobe-3.0 EPSF-3.0\n%%BoundingBox: 72 72 540 540\n%%EndComments\n%%BeginProlog\n"
       b"/bop { 1 setlinecap } def\n/f1 { 0.500 /Helvetica sf } def\n%%EndProlog\n%%Page: 1 1\n"
       b"col10\n0 0 10 10 fb\ngrestore\n%%Trailer\n%%EOF\n")


def _pnm(width: int, height: int, changed: int | None = None) -> bytes:
    raster = bytearray(b"\xff" * (width * height * 3))
    if changed is not None:
        raster[changed * 3] = 0
    return f"P6\n{width} {height}\n255\n".encode() + bytes(raster)


# (comparator, label, expected, actual, should match)
SELF_TEST_PAIRS = (
    ("ps-text", "identical", _PS, _PS, True),
    ("ps-text", "one byte off", _PS, _PS.replace(b"0 0 10 10 fb", b"0 0 10 11 fb"), False),
    ("ps-text", "different size", _PS, _PS[:-6], False),
    ("pnm-image", "identical", _pnm(4, 3), _pnm(4, 3), True),
    ("pnm-image", "one pixel off", _pnm(4, 3), _pnm(4, 3, changed=5), False),
    ("pnm-image", "different size", _pnm(4, 3), _pnm(3, 4), False),
    ("svg-shape", "identical", b'<svg width="512" height="484"/>', b'<svg width="512" height="484"/>', True),
    ("svg-shape", "unit suffix", b'<svg width="512pt" height="484pt"/>',
     b'<svg xmlns="http://www.w3.org/2000/svg" width="512" height="484"><rect/></svg>', True),
    ("svg-shape", "different size", b'<svg width="512pt" height="484pt"/>', b'<svg width="512" height="485"/>',
     False),
)


def self_test(stream=sys.stdout) -> int:
    """Run SELF_TEST_PAIRS; 0 when every verdict is the expected one, else 1."""
    failures = 0
    for comparator, label, expected, actual, should_match in SELF_TEST_PAIRS:
        result = compare_bytes(expected, actual, comparator)
        ok = result.equal == should_match
        failures += not ok
        verdict = "equivalent" if result.equal else f"different: {result.detail}"
        print(f"{'ok  ' if ok else 'FAIL'} {comparator} {label}: {verdict}", file=stream)
    print(f"self-test: {len(SELF_TEST_PAIRS) - failures}/{len(SELF_TEST_PAIRS)} passed", file=stream)
    return 1 if failures else 0


# The density comparators (m13-tapeout-fill task 4.3): density-text (check_density.py report text) and
# density-json[:tol=<abs>] (hefesto.density/1 reports, exact or against a KLayout deck's projection).
_DENSITY = (b"Started reading GDS: 12/02/26 10:00:00\nEnded: 12/02/26 10:00:09\n"
            b"Stepped area density results (total tiles = 1):\n\nMET1 Density:\nTile (0, 0):   0.500\n")
_REPORT = (b'{"schema": "hefesto.density/1", "rules": [{"id": "MET1", "windows": '
           b'[{"origin": [0, 0], "value": 0.5, "pass": true}]}]}')
_DECK = b'{"schema": "hefesto.density/1", "rules": [{"id": "MET1", "failing_windows": []}]}'
DENSITY_SELF_TEST_PAIRS = (
    ("density-text", "identical", _DENSITY, _DENSITY, True),
    ("density-text", "other time stamps", _DENSITY, _DENSITY.replace(b"10:00:09", b"11:30:00"), True),
    ("density-text", "one window off", _DENSITY, _DENSITY.replace(b"0.500", b"0.501"), False),
    ("density-json", "identical", _REPORT, _REPORT, True),
    ("density-json", "value off", _REPORT, _REPORT.replace(b"0.5,", b"0.5004,"), False),
    ("density-json:tol=0.001", "value within tolerance", _REPORT, _REPORT.replace(b"0.5,", b"0.5004,"), True),
    ("density-json:tol=0.001", "deck projection", _DECK, _REPORT, True),
    ("density-json:tol=0.001", "deck window missing", _DECK, _REPORT.replace(b"true", b"false"), False),
)


# The density pairs run after the plot pairs, with their own summary line (the plot summary is unchanged).
# A name of its own, so a later wrapper of self_test does not rebind the one this calls.
_self_test_before_density = self_test


def self_test(stream=sys.stdout) -> int:
    """Run SELF_TEST_PAIRS, then DENSITY_SELF_TEST_PAIRS; 0 when every verdict is the expected one, else 1."""
    status = _self_test_before_density(stream)
    failures = 0
    for comparator, label, expected, actual, should_match in DENSITY_SELF_TEST_PAIRS:
        result = compare_bytes(expected, actual, comparator)
        ok = result.equal == should_match
        failures += not ok
        verdict = "equivalent" if result.equal else f"different: {result.detail}"
        print(f"{'ok  ' if ok else 'FAIL'} {comparator} {label}: {verdict}", file=stream)
    total = len(DENSITY_SELF_TEST_PAIRS)
    print(f"density self-test: {total - failures}/{total} passed", file=stream)
    return 1 if failures or status else 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(prog="python3 -m compare", description=__doc__.split("\n", 1)[0])
    parser.add_argument("expected", type=Path, nargs="?")
    parser.add_argument("actual", type=Path, nargs="?")
    parser.add_argument("--comparator", default="bytes",
                        help="one of " + ", ".join(sorted(COMPARATORS)) + "; spice-cap:<node>[,<node>...]")
    parser.add_argument("--mask", action="append", default=[], help="mask name (repeatable)")
    parser.add_argument("--display", choices=sorted(DISPLAYS), help="render a difference with this view")
    parser.add_argument("--self-test", action="store_true", help="check the plot comparators on built-in pairs")
    args = parser.parse_args(argv)
    if args.self_test:
        return self_test()
    if args.expected is None or args.actual is None:
        parser.error("EXPECTED and ACTUAL are required (or --self-test)")
    try:
        result = compare_bytes(args.expected.read_bytes(), args.actual.read_bytes(), args.comparator, args.mask,
                               args.display)
    except (OSError, ValueError) as error:
        print(f"compare: {error}", file=sys.stderr)
        return 2
    print("equivalent" if result.equal else f"different: {result.detail}")
    return 0 if result.equal else 1


# The sign-off comparators (m13-tapeout-signoff task 6.2) check their own pairs after the plot comparators',
# with their own summary line (compare/signoff_results.py SELF_TEST_PAIRS).
from . import signoff_results  # noqa: E402

_plot_self_test = self_test


def self_test(stream=sys.stdout) -> int:  # noqa: F811
    return _plot_self_test(stream) | signoff_results.self_test(stream)


# The digital-flow comparator (m10-digital-flow task 6.2) checks its own pairs after the sign-off ones
# (compare/digital_json.py SELF_TEST_PAIRS).
from . import digital_json  # noqa: E402

_signoff_self_test = self_test


def self_test(stream=sys.stdout) -> int:  # noqa: F811
    return _signoff_self_test(stream) | digital_json.self_test(stream)


# The MCP transcript comparator (m11-agent-mcp-server task 14.1) checks its own pairs after the others,
# with its own summary line (compare/mcp_transcript.py SELF_TEST_PAIRS).
from . import mcp_transcript  # noqa: E402

_before_mcp_self_test = self_test


def self_test(stream=sys.stdout) -> int:  # noqa: F811
    return _before_mcp_self_test(stream) | mcp_transcript.self_test(stream)


# The reliability CSV comparator (m10-reliability task 12.2) checks its own pairs after the others, with its own
# summary line (compare/rel_csv.py SELF_TEST_PAIRS).
from . import rel_csv  # noqa: E402

_before_rel_csv_self_test = self_test


def self_test(stream=sys.stdout) -> int:  # noqa: F811
    return _before_rel_csv_self_test(stream) | rel_csv.self_test(stream)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

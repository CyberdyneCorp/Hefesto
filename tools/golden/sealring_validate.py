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

The ``sealring-validate`` mode of golden-capture.yml (round 3, tasks 2.7 and 12.2; TAPEOUT-SEAL-14) runs it in
two steps:

  sealring_validate.py produce --hefesto-cli <cli> --out <dir> [<case-dir>]
      On the runner: stages TAPEOUT-SEAL-14's inputs into <dir>/work and runs hefesto-cli once per PDK, each
      in its own technology (the rc file and arguments of TAPEOUT-SEAL-01, -07 and -08), writing Hefesto's
      rings sky/advSeal_6um_gen.gds, ihp/sealring_complete.gds and gf180.gds.
  sealring_validate.py check --out <dir>
      In the capture image: runs the case's reference.sh (reference rings, the decks, rules_<pdk>.txt), then
      the same decks on Hefesto's rings (hefesto_<pdk>.lyrdb), compares each pair as above and writes
      <dir>/summary.md; exits 1 when a PDK fails.
"""
from __future__ import annotations

import argparse
import collections
import os
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

GOLDEN = Path(__file__).resolve().parent
CASES = GOLDEN.parents[1] / "tests" / "golden" / "TAPEOUT" / "cases"
SEAL_14 = CASES / "TAPEOUT-SEAL-14"
PDKS = ("sky130A", "ihp-sg13g2", "gf180mcuD")
# Hefesto's generation per PDK: the case whose hefesto-cli arguments (rc file, trust) it reuses, and its script.
HEFESTO_RUNS = {
    "sky130A": ("TAPEOUT-SEAL-01", ["sealring generate sky130A 1000 1000 -dir sky", "quit -noprompt"]),
    "ihp-sg13g2": ("TAPEOUT-SEAL-07", ["file mkdir ihp", "sealring generate ihp-sg13g2 1917.8 -magic -dir ihp", "cd ihp",
                                       "source ../input/post.tcl"]),
    "gf180mcuD": ("TAPEOUT-SEAL-08", ["set cell [sealring generate gf180mcuD 3932 5122 -outer -dir gf]",
                                      "load gf/$cell", "gds write gf180", "quit -noprompt"]),
}
SKY_DECK = "/opt/ref/share/pdk_scripts/sealring_sky130_deck/checks/tech-files/sky130A_mr.drc"
KL_DRC = "input/pdk/{variant}/libs.tech/klayout/tech/drc"
# The decks on Hefesto's rings, with the reference's options (TAPEOUT-SEAL-14 reference.sh).
DECKS = {
    "sky130A": [SKY_DECK, "input=sky/advSeal_6um_gen.gds", "top_cell=advSeal_6um_gen", "feol=true", "beol=true",
                "offgrid=true", "seal=true", "floating_met=false"],
    "ihp-sg13g2": [KL_DRC.format(variant="ihp-sg13g2") + "/ihp-sg13g2.drc", "input=ihp/sealring_complete.gds",
                   "topcell=sealring_complete", "run_mode=deep"],
    "gf180mcuD": [KL_DRC.format(variant="gf180mcuD") + "/gf180mcu.drc", "input=gf180.gds", "topcell=sealring",
                  "variant=D", "run_mode=flat", "threads=1",
                  "decks=all,-density,-antenna,-dnwell,-ldnmos,-ldpmos,-lvpwell,-nat,-nwell"],
}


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


def deck_command(pdk: str, work: Path = Path(".")) -> list[str]:
    """``klayout -b -r <deck> -rd ...`` for Hefesto's ring of ``pdk``, reporting to <work>/hefesto_<pdk>.lyrdb
    (absolute: the decks write a relative report next to their input or their own file)."""
    deck, *options = DECKS[pdk]
    argv = ["klayout", "-b", "-r", deck]
    for option in [*options, f"report={work.resolve() / f'hefesto_{pdk}.lyrdb'}"]:
        argv += ["-rd", option]
    return argv


def _goldenlib():
    sys.path.insert(0, str(GOLDEN))
    from goldenlib import case, external  # noqa: PLC0415 (the compare entry point needs no goldenlib)

    return case, external


def hefesto_argv(cli: Path, pdk: str) -> list[str]:
    """hefesto-cli's arguments for ``pdk``: those of its case, with the script input/hefesto_<pdk>.tcl."""
    case, _ = _goldenlib()
    args = list(case.load_case(CASES / HEFESTO_RUNS[pdk][0]).hefesto["args"])
    args[-1] = f"input/hefesto_{pdk}.tcl"
    return [str(cli), *args]


def stage_case(case_dir: Path, work: Path) -> None:
    case, external = _goldenlib()
    if work.exists():
        shutil.rmtree(work)
    shutil.copytree(case_dir / "input", work / "input")
    external.stage(case.load_case(case_dir).externals, work / "input")


def produce(cli: Path, out: Path, case_dir: Path = SEAL_14) -> int:
    """Hefesto's three rings in <out>/work; 1 when a hefesto-cli run fails (its log is <out>/hefesto_<pdk>.log)."""
    work = out / "work"
    stage_case(case_dir, work)
    failed = False
    for pdk, (_, script) in HEFESTO_RUNS.items():
        (work / "input" / f"hefesto_{pdk}.tcl").write_text("\n".join(script) + "\n", encoding="utf-8")
        env = {**os.environ, "PDK_ROOT": str(work / "input" / "pdk"), "PDK": pdk, "MAGTYPE": "mag"}
        proc = subprocess.run(hefesto_argv(cli, pdk), cwd=work, env=env, capture_output=True, text=True, check=False)
        (out / f"hefesto_{pdk}.log").write_text(proc.stdout + proc.stderr, encoding="utf-8")
        print(f"{pdk}: hefesto-cli exit {proc.returncode}")
        failed = failed or proc.returncode != 0
    return 1 if failed else 0


def check(out: Path) -> int:
    """The reference run, the decks on Hefesto's rings and the comparison; writes <out>/summary.md."""
    work = out / "work"
    env = {**os.environ, "PDK_ROOT": str(work / "input" / "pdk"), "MAGTYPE": "mag"}
    reference = subprocess.run(["sh", "input/reference.sh"], cwd=work, env=env, check=False)
    lines, ok = [f"reference.sh exit {reference.returncode}"], reference.returncode == 0
    for pdk in PDKS:
        proc = subprocess.run(deck_command(pdk, work), cwd=work, env=env, capture_output=True, text=True, check=False)
        (out / f"deck_{pdk}.log").write_text(proc.stdout + proc.stderr, encoding="utf-8")
        try:
            passed, line = validate(pdk, work / f"rules_{pdk}.txt", work / f"hefesto_{pdk}.lyrdb")
        except (OSError, ValueError, ET.ParseError) as error:
            passed, line = False, f"ERROR {pdk}: {error}"
        lines.append(line)
        ok = ok and passed
    for name in [f"rules_{p}.txt" for p in PDKS] + [f"hefesto_{p}.lyrdb" for p in PDKS]:
        if (work / name).is_file():
            shutil.copyfile(work / name, out / name)
    text = "## sealring-validate (TAPEOUT-SEAL-14)\n\n" + "\n".join(f"- {line}" for line in lines) + "\n"
    (out / "summary.md").write_text(text, encoding="utf-8")
    print(text, end="")
    return 0 if ok else 1


def steps_main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(prog="sealring_validate.py")
    sub = parser.add_subparsers(dest="step", required=True)
    p_produce = sub.add_parser("produce")
    p_produce.add_argument("--hefesto-cli", required=True, type=Path)
    p_produce.add_argument("--out", required=True, type=Path)
    p_produce.add_argument("case", nargs="?", type=Path, default=SEAL_14)
    p_check = sub.add_parser("check")
    p_check.add_argument("--out", required=True, type=Path)
    args = parser.parse_args(argv)
    if args.step == "produce":
        return produce(args.hefesto_cli.resolve(), args.out.resolve(), args.case)
    return check(args.out.resolve())


def main(argv: list[str] | None = None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if argv and argv[0] in ("produce", "check"):
        return steps_main(argv)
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

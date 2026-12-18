#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Generated inputs of the digital-flow benchmark (openspec/changes/m10-digital-flow design D18, task 15.1).

Every input is generated on the machine that runs the benchmark (perf.yml's digital-bench job), deterministically
from a seed, and never committed:

  block      a synthetic block in a run's ``final/`` layout (``final/gds/<name>.gds``, ``final/lef/<name>.lef``):
             ``--instances`` placements of 16 small sky130-style cells in rows (alternate rows flipped), wire
             rectangles on met1 and met2 until the GDS reaches ``--target-mib``, 32 signal pins on met2 at the
             bottom edge (label 69/5, pin 69/16) plus VPWR and VGND on met4, every coordinate on the 5 nm grid.
             The defaults (1,000,000 instances, 200 MiB) are D18's "synthetic 200 MiB block GDS".
  metrics    ``final/metrics.json`` with ``--count`` metrics (D18: 1,000,000).
  magic-drc  ``drc.magic.rpt`` with ``--count`` boxes over 50 rules (D18: 1,000,000; the mapping row uses 100,000).
  antenna    ``antenna.rpt`` with ``--count`` violations (D18: 100,000).
  log        ``flow.log`` of ``--target-mib`` MiB of LibreLane-style lines (D18: 300 MiB).
  runs       ``--count`` run folders under ``<design>/runs/`` with ``hefesto-run.json`` (D18: 1,000).

    python3 bench/digital/generate.py block OUT_DIR [--name big] [--instances N] [--target-mib M] [--seed S]
    python3 bench/digital/generate.py metrics|magic-drc|antenna|log FILE [--count N | --target-mib M]
    python3 bench/digital/generate.py runs DESIGN_DIR [--count N]

Owner: PERF.
"""
from __future__ import annotations

import argparse
import io
import json
import random
import struct
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import BinaryIO

MIB = 1024 * 1024
SEED = 20261215
SITE_W = 460       # nm, sky130_fd_sc_hd unit site
ROW_H = 2720       # nm
CELL_WIDTHS = (2, 3, 3, 4, 4, 4, 5, 5, 6, 6, 7, 8, 9, 10, 12, 16)  # sites, one per cell
PIN_COUNT = 32
MET1, MET2, MET4, LI1 = (68, 20), (69, 20), (71, 20), (67, 20)
MET2_PIN, MET2_LABEL, MET4_PIN, MET4_LABEL = (69, 16), (69, 5), (71, 16), (71, 5)


# --- GDS records -----------------------------------------------------------------------------------------------

def record(rtype: int, payload: bytes = b"") -> bytes:
    return struct.pack(">HH", 4 + len(payload), rtype) + payload


def ascii_record(rtype: int, text: str) -> bytes:
    data = text.encode("ascii")
    return record(rtype, data + (b"\0" if len(data) % 2 else b""))


def real8(value: float) -> bytes:
    """GDS excess-64 base-16 real."""
    if value == 0:
        return bytes(8)
    sign = 0x80 if value < 0 else 0
    value = abs(value)
    exponent = 64
    while value >= 1:
        value /= 16
        exponent += 1
    while value < 1 / 16:
        value *= 16
        exponent -= 1
    mantissa = int(value * (1 << 56) + 0.5)
    return bytes([sign | exponent]) + mantissa.to_bytes(7, "big")


DATES = struct.pack(">12h", 2026, 12, 15, 0, 0, 0, 2026, 12, 15, 0, 0, 0)
ENDEL = record(0x1100)


def boundary(layer: tuple[int, int], x0: int, y0: int, x1: int, y1: int) -> bytes:
    xy = struct.pack(">10i", x0, y0, x1, y0, x1, y1, x0, y1, x0, y0)
    return (record(0x0800) + record(0x0D02, struct.pack(">h", layer[0])) + record(0x0E02, struct.pack(">h", layer[1]))
            + record(0x1003, xy) + ENDEL)


def text_element(layer: tuple[int, int], x: int, y: int, label: str) -> bytes:
    return (record(0x0C00) + record(0x0D02, struct.pack(">h", layer[0])) + record(0x1602, struct.pack(">h", layer[1]))
            + record(0x1003, struct.pack(">2i", x, y)) + ascii_record(0x1906, label) + ENDEL)


def sref_prefix(name: str, flipped: bool) -> bytes:
    """An SREF up to its XY record (the XY payload follows)."""
    strans = record(0x1A01, struct.pack(">H", 0x8000)) if flipped else b""
    return record(0x0A00) + ascii_record(0x1206, name) + strans + struct.pack(">HH", 12, 0x1003)


def library_header(name: str) -> bytes:
    return (record(0x0002, struct.pack(">h", 600)) + record(0x0102, DATES) + ascii_record(0x0206, name)
            + record(0x0305, real8(1e-3) + real8(1e-9)))


def structure(name: str, body: bytes) -> bytes:
    return record(0x0502, DATES) + ascii_record(0x0606, name) + body + record(0x0700)


# --- the synthetic block -----------------------------------------------------------------------------------------

@dataclass
class BlockPlan:
    name: str
    instances: int
    target_bytes: int
    seed: int = SEED

    @property
    def per_row(self) -> int:
        return max(1, int(round((self.instances * 2.2) ** 0.5)))

    @property
    def rows(self) -> int:
        return -(-self.instances // self.per_row)

    @property
    def width(self) -> int:
        mean_sites = sum(CELL_WIDTHS) / len(CELL_WIDTHS)
        return snap(int(self.per_row * mean_sites * SITE_W * 1.1) + 40_000)

    @property
    def height(self) -> int:
        return self.rows * ROW_H + 40_000


def snap(value: int, grid: int = 10) -> int:
    return value - value % grid


def cell_name(prefix: str, index: int) -> str:
    return f"{prefix}_cell_{index:02d}"


def cell_structures(prefix: str) -> bytes:
    """16 small cells: an li1 body, met1 power rails top and bottom, one met1 pin stub."""
    out = bytearray()
    for i, sites in enumerate(CELL_WIDTHS):
        w = sites * SITE_W
        body = (boundary(LI1, 170, 340, w - 170, ROW_H - 340) + boundary(MET1, 0, -240, w, 240)
                + boundary(MET1, 0, ROW_H - 240, w, ROW_H + 240) + boundary(MET1, 150, 1000, 330, 1700))
        out += structure(cell_name(prefix, i), body)
    return bytes(out)


def placements(plan: BlockPlan, rng: random.Random) -> bytes:
    """The rows of SREFs from (20 um, 20 um); odd rows mirrored about x (MX, origin at the row's top)."""
    prefixes = [[sref_prefix(cell_name(plan.name, i), flipped) for i in range(len(CELL_WIDTHS))]
                for flipped in (False, True)]
    out = bytearray()
    placed = 0
    for row in range(plan.rows):
        flipped = row % 2 == 1
        y = 20_000 + row * ROW_H + (ROW_H if flipped else 0)
        x = 20_000
        for _ in range(min(plan.per_row, plan.instances - placed)):
            kind = rng.randrange(len(CELL_WIDTHS))
            out += prefixes[flipped][kind] + struct.pack(">2i", x, y) + ENDEL
            x += CELL_WIDTHS[kind] * SITE_W
        placed += plan.per_row
    return bytes(out)


def wire_chunks(plan: BlockPlan, rng: random.Random, budget: int, chunk: int = 100_000):
    """met1 horizontal and met2 vertical segments, 64 bytes each, until `budget` bytes, in chunks."""
    count = max(0, budget // len(boundary(MET1, 0, 0, 1, 1)))
    x_max, y_max = plan.width - 20_000, plan.height - 20_000
    for start in range(0, count, chunk):
        out = bytearray()
        for i in range(start, min(count, start + chunk)):
            length = snap(rng.randrange(2_000, 60_000))
            x, y = snap(rng.randrange(20_000, x_max - 20_000)), snap(rng.randrange(20_000, y_max - 20_000))
            if i % 2 == 0:
                out += boundary(MET1, x, y, min(x + length, x_max), y + 140)
            else:
                out += boundary(MET2, x, y, x + 140, min(y + length, y_max))
        yield bytes(out)


def pin_positions(plan: BlockPlan) -> list[tuple[str, int]]:
    """(name, x) of the signal pins along the bottom edge, 280 nm wide on met2."""
    step = snap(plan.width // (PIN_COUNT + 1))
    names = [f"in[{i}]" for i in range(PIN_COUNT // 2)] + [f"out[{i}]" for i in range(PIN_COUNT // 2)]
    return [(name, (k + 1) * step) for k, name in enumerate(names)]


def pin_elements(plan: BlockPlan) -> bytes:
    out = bytearray()
    for name, x in pin_positions(plan):
        out += boundary(MET2_PIN, x, 0, x + 280, 1000) + text_element(MET2_LABEL, x + 140, 500, name)
    for name, y in (("VPWR", plan.height - 10_000), ("VGND", 5_000)):
        out += boundary(MET4_PIN, 5_000, y, plan.width - 5_000, y + 3_000)
        out += text_element(MET4_LABEL, plan.width // 2, y + 1_500, name)
    return bytes(out)


def write_block_gds(stream: BinaryIO, plan: BlockPlan) -> int:
    """Streams the block's GDS (the wires alone are about 160 MiB at the D18 size); returns its size."""
    rng = random.Random(plan.seed)
    head = library_header(plan.name) + cell_structures(plan.name)
    places = placements(plan, rng)
    pins = pin_elements(plan)
    top_head = record(0x0502, DATES) + ascii_record(0x0606, plan.name)
    tail = record(0x0700) + record(0x0400)
    written = 0
    for part in (head, top_head, places, pins):
        written += stream.write(part)
    for chunk in wire_chunks(plan, rng, plan.target_bytes - written - len(tail)):
        written += stream.write(chunk)
    return written + stream.write(tail)


def block_gds(plan: BlockPlan) -> bytes:
    stream = io.BytesIO()
    write_block_gds(stream, plan)
    return stream.getvalue()


def um(nm: int) -> str:
    return f"{nm / 1000:.3f}"


def block_lef(plan: BlockPlan) -> str:
    lines = ["VERSION 5.7 ;", "BUSBITCHARS \"[]\" ;", "DIVIDERCHAR \"/\" ;", "UNITS", "  DATABASE MICRONS 1000 ;",
             "END UNITS", f"MACRO {plan.name}", "  CLASS BLOCK ;", "  FOREIGN {0} ;".format(plan.name),
             "  ORIGIN 0 0 ;", f"  SIZE {um(plan.width)} BY {um(plan.height)} ;"]
    for name, x in pin_positions(plan):
        direction = "INPUT" if name.startswith("in") else "OUTPUT"
        lines += [f"  PIN {name}", f"    DIRECTION {direction} ;", "    USE SIGNAL ;", "    PORT",
                  "      LAYER met2 ;", f"        RECT {um(x)} 0.000 {um(x + 280)} 1.000 ;", "    END",
                  f"  END {name}"]
    for name, use, y in (("VPWR", "POWER", plan.height - 10_000), ("VGND", "GROUND", 5_000)):
        lines += [f"  PIN {name}", "    DIRECTION INOUT ;", f"    USE {use} ;", "    PORT", "      LAYER met4 ;",
                  f"        RECT 5.000 {um(y)} {um(plan.width - 5_000)} {um(y + 3_000)} ;", "    END",
                  f"  END {name}"]
    lines += ["  OBS", "    LAYER li1 ;", f"      RECT 0.000 0.000 {um(plan.width)} {um(plan.height)} ;",
              "    LAYER met1 ;", f"      RECT 0.000 0.000 {um(plan.width)} {um(plan.height)} ;", "  END",
              f"END {plan.name}", "END LIBRARY", ""]
    return "\n".join(lines)


def write_block(out: Path, plan: BlockPlan) -> dict:
    (out / "gds").mkdir(parents=True, exist_ok=True)
    (out / "lef").mkdir(parents=True, exist_ok=True)
    with (out / "gds" / f"{plan.name}.gds").open("wb") as stream:
        size = write_block_gds(stream, plan)
    (out / "lef" / f"{plan.name}.lef").write_text(block_lef(plan), encoding="ascii")
    return {"name": plan.name, "instances": plan.instances, "gds_bytes": size, "width_nm": plan.width,
            "height_nm": plan.height, "seed": plan.seed}


# --- reports, logs, runs -----------------------------------------------------------------------------------------

def metrics_json(count: int) -> str:
    """A final/metrics.json of `count` LibreLane-style metric names (``group__name__qualifier:corner``)."""
    parts = ["{\n"]
    for i in range(count):
        sep = ",\n" if i + 1 < count else "\n"
        parts.append(f'  "design__bench__metric_{i // 1000:04d}__corner:c{i % 1000:03d}": {i * 0.25}{sep}')
    parts.append("}\n")
    return "".join(parts)


SPLIT = "-" * 40


def magic_drc_rpt(count: int, rules: int = 50, seed: int = SEED) -> str:
    """Magic's drc.magic.rpt: the cell, then per rule a dashed block of distinct ``<x>um`` boxes."""
    rng = random.Random(seed)
    parts = ["big\n", SPLIT, "\n"]
    per_rule = -(-count // rules)
    written = 0
    for r in range(rules):
        parts += [f"Metal{1 + r % 5} spacing < 0.14um (met{1 + r % 5}.{r})\n", SPLIT, "\n"]
        for _ in range(min(per_rule, count - written)):
            x, y = rng.randrange(0, 2_000_000) * 5, rng.randrange(0, 2_000_000) * 5
            parts.append(f" {x / 1000:.3f}um {y / 1000:.3f}um {(x + 140) / 1000:.3f}um {(y + 170) / 1000:.3f}um\n")
            written += 1
        parts += [SPLIT, "\n"]
    parts.append(f"[INFO] COUNT: {count}\n[INFO] Should be divided by 3 or 4\n")
    return "".join(parts)


def antenna_rpt(count: int, seed: int = SEED) -> str:
    """OpenROAD's antenna report: per violation the net, pin, layer and ratio lines."""
    rng = random.Random(seed)
    parts = []
    for i in range(count):
        partial = rng.uniform(401.0, 4000.0)
        parts.append(f"Net: net_{i}\n  Pin: _{i}_/A\n  Layer: met{1 + i % 5}\n"
                     f"    Partial area ratio: {partial:.2f}\n    Required ratio: 400.00 (Gate area) VIOLATED\n")
    return "".join(parts)


LOG_LINES = ("[INFO] Running 'OpenROAD.DetailedRouting' at 'runs/RUN/41-openroad-detailedrouting'...",
             "[INFO DRT-0195] Start detail routing.", "[WARNING GRT-0097] No global routing found for nets.",
             "Setting RC values...", "[INFO GPL-0006] NumInstances:  1000123", "Error: placeholder error line",
             "    [Step 41 of 80] elapsed 00:12:34, memory 2048 MiB")


def write_flow_log(path: Path, target_bytes: int) -> int:
    """A flow.log of `target_bytes` from repeated LibreLane-style lines (numbered so no two are equal)."""
    path.parent.mkdir(parents=True, exist_ok=True)
    written = 0
    with path.open("w", encoding="ascii") as out:
        n = 0
        while written < target_bytes:
            chunk = "".join(f"{LOG_LINES[(n + k) % len(LOG_LINES)]} #{n + k}\n" for k in range(10_000))
            out.write(chunk)
            written += len(chunk)
            n += 10_000
    return written


def write_runs(design: Path, count: int) -> int:
    """`count` runs: runs/RUN_<n>/hefesto-run.json plus a resolved.json and one step folder each."""
    for i in range(count):
        run = design / "runs" / f"RUN_2026-12-{1 + i % 28:02d}_{i // 28 % 24:02d}-{i % 60:02d}-{i:04d}"
        (run / "01-verilator-lint").mkdir(parents=True, exist_ok=True)
        record_json = {"schema": 1, "tag": run.name, "status": "succeeded", "started": "2026-12-01T00:00:00Z",
                       "ended": "2026-12-01T00:10:00Z", "librelane": {"version": "3.0.17"},
                       "pdk": {"variant": "sky130A"}}
        (run / "hefesto-run.json").write_text(json.dumps(record_json, indent=2) + "\n", encoding="ascii")
        (run / "resolved.json").write_text('{"DESIGN_NAME": "spm"}\n', encoding="ascii")
    (design / "config.json").write_text('{"DESIGN_NAME": "spm"}\n', encoding="ascii")
    return count


# --- command line ------------------------------------------------------------------------------------------------

def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("kind", choices=("block", "metrics", "magic-drc", "antenna", "log", "runs"))
    parser.add_argument("out", type=Path)
    parser.add_argument("--name", default="big")
    parser.add_argument("--instances", type=int, default=1_000_000)
    parser.add_argument("--target-mib", type=float, default=None)
    parser.add_argument("--count", type=int, default=None)
    parser.add_argument("--seed", type=int, default=SEED)
    return parser.parse_args(argv)


DEFAULT_COUNTS = {"metrics": 1_000_000, "magic-drc": 1_000_000, "antenna": 100_000, "runs": 1_000}
TEXT_GENERATORS = {"metrics": metrics_json, "magic-drc": magic_drc_rpt, "antenna": antenna_rpt}


def generate(args: argparse.Namespace) -> dict:
    count = args.count if args.count is not None else DEFAULT_COUNTS.get(args.kind, 0)
    if args.kind == "block":
        target = int((args.target_mib if args.target_mib is not None else 200) * MIB)
        return write_block(args.out, BlockPlan(args.name, args.instances, target, args.seed))
    if args.kind == "log":
        target = int((args.target_mib if args.target_mib is not None else 300) * MIB)
        return {"bytes": write_flow_log(args.out, target)}
    if args.kind == "runs":
        return {"runs": write_runs(args.out, count)}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    text = TEXT_GENERATORS[args.kind](count)
    args.out.write_text(text, encoding="ascii")
    return {"count": count, "bytes": len(text)}


def main(argv: list[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)
    print(json.dumps({"kind": args.kind, "out": str(args.out), **generate(args)}))
    return 0


if __name__ == "__main__":
    sys.exit(main())

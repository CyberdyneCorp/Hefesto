# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Run a pinned KLayout density deck on a case's layouts and reduce its report (m13-tapeout-fill design D16).

tools/golden/authoring/tapeout_fill_cases.py copies this file into the input/ of every KLayout-referenced
TAPEOUT fill case as ``klayout_density.py``. It runs only in the capture image (KLayout and the decks are
there, pins.toml ``[tools.klayout]`` and ``[pdk_scripts.*]``; P-18: Hefesto never links or runs KLayout)::

    python3 input/klayout_density.py input/deck.toml

``input/deck.toml`` names the deck and the layouts::

    schema = 1
    deck = "ihp"                     # ihp | gf180mcu | mpw-precheck (DECKS below)
    mode = "projection"              # projection: one <top>.json per layout (the name of Hefesto's report)
                                     # rules: one rules.json over all layouts (TAPEOUT-FILL-DEN-10)
    [[layouts]]
    gds = "input/chip.gds"
    top = "chip"
    density = 0.25                   # rules mode only: the density every density layer has in this layout

The deck runs once per layout (``klayout -b -r <deck> -rd ...``, its report in ``<top>.lyrdb`` and its
console in ``<top>.log`` in the work directory). What the deck states is then written in the shape of
``hefesto.density/1`` (compare/density_json.py, the ``density-json:tol=<abs>`` projection):

* projection: ``rules`` in the order the deck executed them (its ``Executing rule <id>`` lines), each
  ``{"id", "pass"}``; a rule with report items is failing and carries ``failing_windows`` (window items:
  origin and size in µm, ``value`` = the item's ``ratio_percent`` / 100) or ``value`` (global items).
  The mpw_precheck deck logs ``<layer>_ca_density is <v>``: its rules ``<layer>.pd.1d`` carry ``value``
  = 1 - v and ``pass``. (Q-TAPEOUT-10 expected the deck to sum unmerged areas; KLayout 0.30.0 measures the
  merged area of ``polygons(a, b)``, so the deck's value is the merged density: TAPEOUT-FILL-DEN-06.)
* rules: every rule the deck executed, with its ``scope`` (``global`` when each marker is the chip extent,
  else ``region``) and the bound the stepped layouts show: ``min`` t when the rule fires exactly for the
  densities below t, ``max`` t when it fires exactly above t. The per-rule block ``deck`` (not compared)
  holds the report description, the measured layer named in the deck's ``<Layer> ratio:`` log line and
  the densities at which the rule fired.

The ``reference`` block names the deck, its pin and KLayout's version (not compared). Exit status 1 when
a deck run fails (its console tail on stderr).
"""
from __future__ import annotations

import json
import os
import re
import subprocess
import sys
import tomllib
import xml.etree.ElementTree as ET
from pathlib import Path

SCRIPTS = Path("/opt/ref/share/pdk_scripts")
SCHEMA = "hefesto.density/1"
TIMEOUT_S = 600

# deck kind -> (pin name, deck path under SCRIPTS/<pin>, -rd variables besides input and report)
DECKS = {
    "mpw-precheck": ("mpw_precheck", "checks/drc_checks/klayout/met_min_ca_density.lydrc", {"top_cell": "{top}"}),
    "ihp": ("ihp_klayout", "ihp-sg13g2/libs.tech/klayout/tech/drc/rule_decks/density.drc",
            {"topcell": "{top}", "threads": "1"}),
    "gf180mcu": ("gf180mcu_fd_pv", "klayout/drc/gf180mcu.drc",
                 {"topcell": "{top}", "variant": "D", "decks": "density", "run_mode": "flat", "workers": "1",
                  "threads": "1"}),
}

_EXECUTING = re.compile(r"Executing rule (\S+)")
_CA_DENSITY = re.compile(r"\b(\w+)_ca_density is (-?[0-9.]+(?:[eE][-+]?\d+)?)")
_RATIO = re.compile(r": (\w[\w ]*?) ratio: (-?[0-9.]+(?:[eE][-+]?\d+)?) %")
_BBOX = re.compile(r"\((-?[0-9.]+),(-?[0-9.]+)\) - \((-?[0-9.]+),(-?[0-9.]+)\)")
_RATIO_PERCENT = re.compile(r"ratio_percent\s*:\s*(-?[0-9.]+)")
_POINT = re.compile(r"(-?[0-9.]+),(-?[0-9.]+)")


class DeckError(RuntimeError):
    """A deck run failed or its report could not be read."""


def deck_path(kind: str) -> Path:
    pin, rel, _ = DECKS[kind]
    return SCRIPTS / pin / rel


def klayout_argv(kind: str, gds: str, top: str, report: str) -> list[str]:
    variables = {"input": gds, "report": report, **{k: v.format(top=top) for k, v in DECKS[kind][2].items()}}
    flags = [arg for key, value in variables.items() for arg in ("-rd", f"{key}={value}")]
    return ["klayout", "-b", "-r", str(deck_path(kind)), *flags]


def run_deck(kind: str, layout: dict, work: Path) -> tuple[str, Path]:
    """Run the deck on one layout; its console text and report path."""
    top = layout["top"]
    report = work / f"{top}.lyrdb"
    env = {**os.environ, "HOME": "/tmp", "QT_QPA_PLATFORM": "offscreen"}
    proc = subprocess.run(klayout_argv(kind, layout["gds"], top, str(report)), cwd=work, env=env,
                          capture_output=True, text=True, timeout=TIMEOUT_S, check=False)
    console = proc.stdout + proc.stderr
    (work / f"{top}.log").write_text(console, encoding="utf-8")
    if proc.returncode != 0 or not report.is_file():
        raise DeckError(f"{kind} deck on {top}: exit {proc.returncode}\n{console[-4000:]}")
    return console, report


def _unquote(text: str) -> str:
    text = (text or "").strip()
    return text[1:-1] if len(text) >= 2 and text[0] == text[-1] == "'" else text


def read_report(path: Path) -> tuple[dict[str, str], list[tuple[str, list[str]]]]:
    """A KLayout report database: category descriptions by name, and the items as (category, values)."""
    try:
        root = ET.parse(path).getroot()
    except ET.ParseError as error:
        raise DeckError(f"{path}: {error}") from None
    categories = {}
    for category in root.iter("category"):
        name = _unquote(category.findtext("name"))
        if name:
            categories[name] = (category.findtext("description") or "").strip()
    items = []
    for item in root.iter("item"):
        values = [(v.text or "").strip() for v in item.iter("value")]
        items.append((_unquote(item.findtext("category")), values))
    return categories, items


def executed_rules(console: str) -> list[str]:
    """The rule ids of the deck's ``Executing rule <id>`` lines, in order, once each."""
    seen: list[str] = []
    for rule in _EXECUTING.findall(console):
        if rule not in seen:
            seen.append(rule)
    return seen


def _bbox(points: list[tuple[str, str]]) -> tuple[float, float, float, float]:
    xs, ys = [float(x) for x, _ in points], [float(y) for _, y in points]
    return min(xs), min(ys), max(xs), max(ys)


def _polygon_box(values: list[str]) -> tuple[float, float, float, float] | None:
    """The bounding box of an item's first polygon or box value."""
    shapes = (v for v in values if v.startswith(("polygon:", "box:")))
    points = next((p for p in (_POINT.findall(v.split(":", 1)[1]) for v in shapes) if p), None)
    return _bbox(points) if points else None


def _ratio(values: list[str]) -> float | None:
    for value in values:
        match = _RATIO_PERCENT.search(value)
        if match:
            return round(float(match.group(1)) / 100.0, 9)
    return None


def window_entry(values: list[str]) -> dict:
    """One failing window of an IHP local-density item: origin, size and value."""
    box = None
    for value in values:
        match = _BBOX.search(value) if "window_bbox_um" in value else None
        if match:
            box = tuple(float(g) for g in match.groups())
    box = box or _polygon_box(values) or (0.0, 0.0, 0.0, 0.0)
    return {"origin": [box[0], box[1]], "size": [round(box[2] - box[0], 6), round(box[3] - box[1], 6)],
            "value": _ratio(values)}


def ihp_rule(rule: str, items: list[list[str]]) -> dict:
    if not items:
        return {"id": rule, "pass": True}
    if any("Global Density Violation" in v for v in items[0]):
        return {"id": rule, "value": _ratio(items[0]), "pass": False}
    windows = sorted((window_entry(v) for v in items), key=lambda w: (w["origin"][1], w["origin"][0]))
    return {"id": rule, "pass": False, "failing_windows": windows}


def mpw_rules(console: str, failing: set[str]) -> list[dict]:
    rules = []
    for layer, value in _CA_DENSITY.findall(console):
        rule = f"{layer}.pd.1d"
        rules.append({"id": rule, "value": round(1.0 - float(value), 9), "pass": rule not in failing})
    return rules


def projection(kind: str, console: str, report: Path) -> list[dict]:
    _, items = read_report(report)
    by_rule: dict[str, list[list[str]]] = {}
    for category, values in items:
        by_rule.setdefault(category, []).append(values)
    if kind == "mpw-precheck":
        return mpw_rules(console, set(by_rule))
    return [ihp_rule(rule, by_rule.get(rule, [])) for rule in executed_rules(console)]


def klayout_version() -> str:
    try:
        proc = subprocess.run(["klayout", "-v"], capture_output=True, text=True, timeout=60, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return "unknown"
    return (proc.stdout or proc.stderr).strip() or "unknown"


def reference_block(kind: str) -> dict:
    pin_file = SCRIPTS / DECKS[kind][0] / "PIN"
    pin = pin_file.read_text(encoding="utf-8").split() if pin_file.is_file() else []
    return {"tool": klayout_version(), "deck": DECKS[kind][1], "repo": pin[0] if pin else "",
            "commit": pin[1] if len(pin) > 1 else ""}


def write_json(path: Path, data: dict) -> None:
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def ratio_layers(console: str) -> dict[str, str]:
    """The measured layer of each rule: the ``<Layer> ratio:`` line after its ``Executing rule`` line."""
    layers, current = {}, None
    for line in console.splitlines():
        executing = _EXECUTING.search(line)
        if executing:
            current = executing.group(1)
            continue
        ratio = _RATIO.search(line)
        if ratio and current and current not in layers:
            layers[current] = ratio.group(1)
    return layers


def _bound(fired: list[float], clear: list[float]) -> dict:
    """``min`` t when the rule fires exactly below t, ``max`` t when exactly above t, else nothing."""
    if not fired or not clear:
        return {}
    if max(fired) < min(clear):
        return {"min": min(clear)}
    if min(fired) > max(clear):
        return {"max": max(clear)}
    return {}


class RuleObservations:
    """What the stepped layouts show of each rule (rules mode)."""

    def __init__(self) -> None:
        self.order: list[str] = []
        self.fired: dict[str, list[float]] = {}
        self.clear: dict[str, list[float]] = {}
        self.region: set[str] = set()
        self.descriptions: dict[str, str] = {}
        self.layers: dict[str, str] = {}

    def add(self, density: float, console: str, report: Path, extent: tuple) -> None:
        categories, items = read_report(report)
        self.descriptions.update(categories)
        for rule, layer in ratio_layers(console).items():
            self.layers.setdefault(rule, layer)
        fired = {category for category, _ in items}
        for category, values in items:
            if _polygon_box(values) != extent:
                self.region.add(category)
        for rule in executed_rules(console):
            if rule not in self.order:
                self.order.append(rule)
            (self.fired if rule in fired else self.clear).setdefault(rule, []).append(density)

    def rule(self, rule: str) -> dict:
        fired, clear = sorted(self.fired.get(rule, [])), sorted(self.clear.get(rule, []))
        scope = "region" if rule in self.region else "global"
        entry = {"id": rule, "scope": scope, **(_bound(fired, clear) if scope == "global" else {})}
        entry["deck"] = {"description": self.descriptions.get(rule, ""), "layer": self.layers.get(rule),
                         "fired_at": fired}
        return entry


def run_projection(spec: dict, work: Path) -> None:
    kind = spec["deck"]
    for layout in spec["layouts"]:
        console, report = run_deck(kind, layout, work)
        data = {"schema": SCHEMA, "reference": reference_block(kind), "rules": projection(kind, console, report)}
        write_json(work / f"{layout['top']}.json", data)


def run_rules(spec: dict, work: Path) -> None:
    kind, observations = spec["deck"], RuleObservations()
    extent = tuple(float(c) for c in spec["extent_um"])
    for layout in spec["layouts"]:
        console, report = run_deck(kind, layout, work)
        observations.add(float(layout["density"]), console, report, extent)
    reference = {**reference_block(kind), "densities": [float(lay["density"]) for lay in spec["layouts"]]}
    data = {"schema": SCHEMA, "reference": reference, "rules": [observations.rule(r) for r in observations.order]}
    write_json(work / "rules.json", data)


def main(argv: list[str]) -> int:
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    spec = tomllib.loads(Path(argv[0]).read_text(encoding="utf-8"))
    work = Path.cwd()
    try:
        (run_rules if spec.get("mode") == "rules" else run_projection)(spec, work)
    except (DeckError, subprocess.TimeoutExpired, OSError, KeyError, ValueError) as error:
        print(f"klayout_density: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

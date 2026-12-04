#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Write LibreLane's variable catalogue and step lists as data (openspec/changes/m10-digital-flow task 6.3;
Q-DIGITAL-20, -21; design D2).

Runs **inside the pinned LibreLane image only** (golden-capture.yml ``librelane-fixtures`` job), with the image's
Python, which imports the image's own ``librelane`` package. It reads the variable and flow definitions and writes:

``librelane-<version>-variables.json``
    ``{"schema": 1, "tool": "librelane", "version", "commit", "image", "tested_versions": [...],
    "variables": {<name>: {"type", "optional", "default", "units", "pdk", "deprecated_names", "description",
    "owners": ["universal" | "flow:<Flow>" | <step id>, ...]}}, "flows": {<Flow>: [<variable name>, ...]}}``.
    The configuration editor reads it for the installation's version and flow; no process is started to describe
    variables (Q-DIGITAL-20).
``librelane-<version>-steps.json``
    ``{"schema": 1, ..., "flows": {<Flow>: {"count": N, "steps": [{"ordinal", "id", "name", "gated_by"}]}}}`` for
    every sequential flow: the progress total of Requirement "Progress reporting" (Q-DIGITAL-21).

Only data is written: no LibreLane code is copied (design D2). Both files are deterministic for one image (keys in
LibreLane's declaration order, flows sorted by name, JSON with two-space indentation and a final newline).

Usage (in the image):  python3 catalogue.py --out DIR --commit SHA --image REF [--tested 3.0.17 ...]
"""
from __future__ import annotations

import argparse
import decimal
import enum
import fnmatch
import json
import pathlib
import sys


def jsonable(value):
    """A variable default as JSON: decimals keep their text, paths and enums become strings."""
    if value is None or isinstance(value, (bool, int, str)):
        return value
    if isinstance(value, float):
        return value if value == value and value not in (float("inf"), float("-inf")) else repr(value)
    if isinstance(value, decimal.Decimal):
        return str(value)
    if isinstance(value, enum.Enum):
        return value.name
    if isinstance(value, (pathlib.PurePath,)):
        return str(value)
    if isinstance(value, (list, tuple)):
        return [jsonable(v) for v in value]
    if isinstance(value, dict):
        return {str(k): jsonable(v) for k, v in value.items()}
    return repr(value)


def deprecated(variable) -> list[str]:
    return [n[0] if isinstance(n, tuple) else n for n in getattr(variable, "deprecated_names", [])]


def describe(variable, repr_type) -> dict:
    return {"type": repr_type(variable.type), "optional": bool(variable.optional), "default": jsonable(variable.default),
            "units": variable.units, "pdk": bool(variable.pdk), "deprecated_names": deprecated(variable),
            "description": variable.description, "owners": []}


def sequential_flows(flow_factory, sequential_cls) -> dict[str, type]:
    flows = {}
    for name in sorted(flow_factory.list()):
        cls = flow_factory.get(name)
        steps = getattr(cls, "Steps", NotImplemented)
        if isinstance(cls, type) and issubclass(cls, sequential_cls) and isinstance(steps, list):
            flows[name] = cls
    return flows


def _add(variables: dict, variable, owner: str, repr_type) -> str:
    entry = variables.setdefault(variable.name, describe(variable, repr_type))
    if owner not in entry["owners"]:
        entry["owners"].append(owner)
    return variable.name


def catalogue(flows: dict[str, type], universal, repr_type) -> tuple[dict, dict]:
    """(variables by name, variable names per flow)."""
    variables: dict = {}
    per_flow: dict[str, list[str]] = {}
    for variable in universal:
        _add(variables, variable, "universal", repr_type)
    for name, cls in flows.items():
        names = [_add(variables, v, "universal", repr_type) for v in universal]
        names += [_add(variables, v, f"flow:{name}", repr_type) for v in cls.config_vars]
        for step in cls.Steps:
            names += [_add(variables, v, step.id, repr_type) for v in step.config_vars]
        per_flow[name] = list(dict.fromkeys(names))
    return variables, per_flow


def step_lists(flows: dict[str, type]) -> dict:
    out = {}
    for name, cls in flows.items():
        gating = getattr(cls, "gating_config_vars", {}) or {}
        steps = []
        for ordinal, step in enumerate(cls.Steps, 1):
            gated = [v for pattern, names in gating.items() if fnmatch.fnmatchcase(step.id, pattern) for v in names]
            steps.append({"ordinal": ordinal, "id": step.id, "name": getattr(step, "name", None) or step.id,
                          "gated_by": list(dict.fromkeys(gated))})
        out[name] = {"count": len(steps), "steps": steps}
    return out


def write(path: pathlib.Path, value: dict) -> None:
    path.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--out", type=pathlib.Path, required=True)
    parser.add_argument("--commit", required=True, help="the pinned LibreLane commit (pins.toml)")
    parser.add_argument("--image", required=True, help="the pinned image reference")
    parser.add_argument("--tested", nargs="+", default=["3.0.17"], help="the tested-version list (Q-DIGITAL-19)")
    args = parser.parse_args(argv)

    import librelane  # noqa: PLC0415 -- the image's own package
    from librelane.config import universal_flow_config_variables  # noqa: PLC0415
    from librelane.config.variable import repr_type  # noqa: PLC0415
    from librelane.flows import Flow, SequentialFlow  # noqa: PLC0415

    version = librelane.__version__
    if version not in args.tested:
        print(f"catalogue: image version {version} is not in the tested list {args.tested}", file=sys.stderr)
        return 1
    flows = sequential_flows(Flow.factory, SequentialFlow)
    variables, per_flow = catalogue(flows, universal_flow_config_variables, repr_type)
    head = {"schema": 1, "tool": "librelane", "version": version, "commit": args.commit, "image": args.image,
            "tested_versions": args.tested, "generated_by": "tools/golden/librelane_fixtures/catalogue.py"}
    args.out.mkdir(parents=True, exist_ok=True)
    write(args.out / f"librelane-{version}-variables.json", {**head, "variables": variables, "flows": per_flow})
    write(args.out / f"librelane-{version}-steps.json", {**head, "flows": step_lists(flows)})
    print(f"catalogue: {len(variables)} variables, {len(flows)} sequential flows "
          f"(Classic: {len(flows.get('Classic', type('', (), {'Steps': []})).Steps)} steps)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

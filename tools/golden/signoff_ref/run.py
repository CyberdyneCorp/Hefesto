# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Runs the reference steps of the sign-off golden cases (m13-tapeout-signoff design D12, task 6.2).

CI only: the ``signoff-ref`` job of ``golden-capture.yml`` runs this in the capture image (KLayout 0.30.0,
Magic 8.3.694, netgen), with ``--network=none``, after ``fetch.py`` has put the pinned precheck checkouts,
PDK trees and Python wheels under ``--src``. It never runs on a developer machine.

For every case ``tests/golden/TAPEOUT/TAPEOUT-SIGNOFF-NN`` whose ``cmd.json`` lists ``reference`` steps, each
step runs in its own directory (``<work>/<case>/<step>/``, with ``input`` linking to a copy of the case's
``input/``):

``python`` / ``python-script``
    a precheck check function or script in KLayout's Python (``klayout -b -r kl_check.py``);
``magic``
    ``magic -dnull -noconsole -rcfile <rc> <script>``;
``netgen``
    ``netgen -batch <argv>``;
``deck``
    a PDK KLayout deck, ``klayout -b -r <deck> -rd <name>=<value>...``.

Each step's result is written to ``<out>/tests/golden/TAPEOUT/<case>/expected/<step>.json``: the verdict,
the message, the return value or exit status, and the log, output and result lines with every absolute
path replaced by its placeholder (``{input}``, ``{out}``, ``{pdk_root}``, ``{<repo>}``), so the three CI
captures can be compared byte for byte. The files a step names in ``keep`` are copied next to it: text with
the same path normalisation, ``.lyrdb`` reports normalised to JSON (and kept raw when asked).
``provenance.json`` records the pins. ``summary.md`` lists every step's verdict.

Exit status: 0 when every step ran (its verdict may be pass or fail), 1 when a step errored or did not
produce a kept file, 2 on a usage error.
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
GOLDEN = REPO / "tests" / "golden" / "TAPEOUT"
STEP_TIMEOUT_S = 3600
REPOS = ("tt_support_tools", "mpw_precheck", "gf180mcu_precheck")


class StepError(RuntimeError):
    """A step that could not produce its result."""


# --- placeholders and normalisation --------------------------------------------------------------------------

class Context:
    """The absolute paths a step's placeholders stand for."""

    def __init__(self, src: Path, work: Path, step_dir: Path) -> None:
        self.values = {"{input}": str(work / "input"), "{out}": str(step_dir), "{work}": str(work),
                       "{pdk_root}": str(src / "pdk")}
        self.values.update({f"{{{name}}}": str(src / "repos" / name) for name in REPOS})
        self.src = src

    def resolve(self, value):
        if isinstance(value, dict):
            return {key: self.resolve(item) for key, item in value.items()}
        if isinstance(value, list):
            return [self.resolve(item) for item in value]
        if isinstance(value, str):
            for token, path in self.values.items():
                value = value.replace(token, path)
        return value

    def normalise(self, text: str) -> str:
        """Absolute paths back to their placeholders, longest first (a step directory is inside the work one)."""
        for token, path in sorted(self.values.items(), key=lambda kv: -len(kv[1])):
            text = text.replace(path, token)
        return text


def normalise_lyrdb(data: bytes, ctx: Context) -> dict:
    """A KLayout report database as JSON: top cell, category names, and the items sorted by category, cell
    and values (category names without their quotes)."""
    if b"<!DOCTYPE" in data:
        raise StepError("report has a DOCTYPE")
    root = ET.fromstring(data)

    def text(element, path):
        found = element.find(path)
        return "" if found is None or found.text is None else found.text

    def categories(parent, prefix=""):
        names = []
        for category in parent.findall("categories/category"):
            name = prefix + text(category, "name")
            names.append(name)
            names += categories(category, name + ".")
        return names

    items = []
    for node in root.findall("items/item"):
        values = [ctx.normalise(v.text or "") for v in node.findall("values/value")]
        items.append({"category": text(node, "category").strip("'"), "cell": text(node, "cell"), "values": values})
    items.sort(key=lambda i: (i["category"], i["cell"], i["values"]))
    counts: dict[str, int] = {}
    for entry in items:
        counts[entry["category"]] = counts.get(entry["category"], 0) + 1
    return {"top_cell": text(root, "top-cell"), "description": ctx.normalise(text(root, "description")),
            "categories": sorted(categories(root)), "counts": dict(sorted(counts.items())), "items": items}


# --- step kinds ----------------------------------------------------------------------------------------------

def run_process(argv: list[str], cwd: Path, env: dict, log: Path) -> subprocess.CompletedProcess:
    full_env = {**os.environ, **env, "HOME": "/tmp", "PYTHONDONTWRITEBYTECODE": "1"}
    try:
        proc = subprocess.run(argv, cwd=cwd, env=full_env, stdin=subprocess.DEVNULL, capture_output=True,
                              timeout=STEP_TIMEOUT_S, check=False)
    except subprocess.TimeoutExpired as error:
        raise StepError(f"timed out after {STEP_TIMEOUT_S} s: {argv[0]}") from error
    log.write_bytes(b"$ " + " ".join(argv).encode() + b"\n" + proc.stdout + b"\n--- stderr\n" + proc.stderr)
    return proc


def site_paths(src: Path) -> list[str]:
    """The pinned wheels (click, PyYAML) and the image's gdstk virtual environment."""
    paths = [str(src / "py")]
    paths += [str(p) for p in sorted(Path("/opt/ref/py/lib").glob("python3*/site-packages"))]
    return paths


def python_step(step: dict, ctx: Context, step_dir: Path) -> dict:
    repo = Path(ctx.resolve(f"{{{step['repo']}}}"))
    spec = {"kind": step["kind"], "cwd": str(repo / step.get("cwd", ".")), "result": str(step_dir / "result.json"),
            "patch": ctx.resolve(step.get("patch", {}))}
    if step["kind"] == "python":
        module = repo / step["module"]
        spec.update(module=str(module), function=step["function"], args=ctx.resolve(step.get("args", [])))
        spec["paths"] = [str(module.parent), *site_paths(ctx.src)]
    else:
        script = repo / step["script"]
        spec.update(script=str(script), argv=ctx.resolve(step.get("argv", [])))
        spec["paths"] = [str(script.parent), *site_paths(ctx.src)]
    spec_path = step_dir / "spec.json"
    spec_path.write_text(json.dumps(spec, indent=2), encoding="utf-8")
    proc = run_process(["klayout", "-b", "-r", str(HERE / "kl_check.py"), "-rd", f"spec={spec_path}"],
                       Path(spec["cwd"]), ctx.resolve(step.get("env", {})), step_dir / "klayout.log")
    result_path = step_dir / "result.json"
    if not result_path.is_file():
        tail = proc.stderr.decode(errors="replace")[-2000:]
        raise StepError(f"klayout exited {proc.returncode} without a result: {tail}")
    return json.loads(result_path.read_text(encoding="utf-8"))


def magic_step(step: dict, ctx: Context, step_dir: Path) -> dict:
    argv = ["magic", "-dnull", "-noconsole", "-rcfile", ctx.resolve(step["rcfile"]), ctx.resolve(step["script"])]
    proc = run_process(argv, step_dir, ctx.resolve(step.get("env", {})), step_dir / "magic.log")
    lines = [line for line in proc.stdout.decode(errors="replace").splitlines() if line.startswith("signoff-ref ")]
    return {"verdict": "pass" if proc.returncode == 0 else "fail", "exit_code": proc.returncode, "result_lines": lines}


def netgen_step(step: dict, ctx: Context, step_dir: Path) -> dict:
    proc = run_process(["netgen", "-batch", *ctx.resolve(step["argv"])], step_dir, ctx.resolve(step.get("env", {})),
                       step_dir / "netgen.log")
    lines = [line for line in proc.stdout.decode(errors="replace").splitlines() if line.startswith("signoff-ref ")]
    return {"verdict": "pass" if proc.returncode == 0 else "fail", "exit_code": proc.returncode, "result_lines": lines}


def deck_step(step: dict, ctx: Context, step_dir: Path) -> dict:
    """A PDK KLayout deck run directly: ``klayout -b -r <deck> -rd <name>=<value>...``; the verdict is the
    exit status and the item count of the report ``-rd report`` names."""
    argv = ["klayout", "-b", "-r", ctx.resolve(step["deck"])]
    for name, value in step["rd"].items():
        argv += ["-rd", f"{name}={ctx.resolve(value)}"]
    proc = run_process(argv, step_dir, ctx.resolve(step.get("env", {})), step_dir / "klayout.log")
    report = Path(ctx.resolve(step["rd"]["report"]))
    items = report.read_bytes().count(b"<item>") if report.is_file() else None
    verdict = "pass" if proc.returncode == 0 and items == 0 else "fail"
    return {"verdict": verdict, "exit_code": proc.returncode, "report_items": items}


KINDS = {"python": python_step, "python-script": python_step, "magic": magic_step, "netgen": netgen_step,
         "deck": deck_step}


# --- cases ---------------------------------------------------------------------------------------------------

def normalised_result(result: dict, ctx: Context) -> dict:
    out = {}
    for key, value in sorted(result.items()):
        if isinstance(value, str):
            value = ctx.normalise(value)
        elif isinstance(value, list):
            value = [ctx.normalise(v) if isinstance(v, str) else v for v in value]
        out[key] = value
    return out


def keep_files(step: dict, ctx: Context, step_dir: Path, expected: Path) -> list[str]:
    kept, missing = [], []
    for entry in step.get("keep", []):
        source = step_dir / entry["from"]
        if not source.is_file():
            missing.append(entry["from"])
            continue
        data = source.read_bytes()
        if entry["format"] == "lyrdb":
            normalised = normalise_lyrdb(data, ctx)
            (expected / f"{entry['to']}.json").write_text(json.dumps(normalised, indent=2) + "\n", encoding="utf-8")
            kept.append(f"{entry['to']}.json")
            if entry.get("raw"):
                (expected / entry["to"]).write_bytes(data)
                kept.append(entry["to"])
        else:
            (expected / entry["to"]).write_text(ctx.normalise(data.decode("utf-8", errors="replace")), encoding="utf-8")
            kept.append(entry["to"])
    if missing:
        raise StepError(f"kept file(s) not written: {', '.join(missing)}")
    return kept


def save_logs(step_dir: Path, expected: Path, name: str) -> None:
    """The step's tool logs (``*.log``, the KLayout, Magic and netgen output) into ``<out>/logs/``, beside the
    artifact's ``tests/`` tree: for review only, never committed (they hold times and memory figures)."""
    logs = expected.parents[4] / "logs" / expected.parent.name / name
    for log in sorted(step_dir.rglob("*.log")):
        target = logs / log.relative_to(step_dir)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(log, target)


def run_step(step: dict, case_work: Path, src: Path, expected: Path) -> dict:
    step_dir = case_work / step["name"]
    step_dir.mkdir(parents=True)
    (step_dir / "input").symlink_to(case_work / "input")
    for directory in step.get("mkdirs", []):  # directories a precheck function expects its caller to create
        (step_dir / directory).mkdir(parents=True)
    ctx = Context(src, case_work, step_dir)
    try:
        result = KINDS[step["kind"]](step, ctx, step_dir)
        result["kept"] = keep_files(step, ctx, step_dir, expected)
    except StepError as error:
        result = {"verdict": "error", "message": str(error)}
    result = normalised_result({"name": step["name"], "kind": step["kind"], **result}, ctx)
    save_logs(step_dir, expected, step["name"])
    (expected / f"{step['name']}.json").write_text(json.dumps(result, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return result


def provenance(cmd: dict, src: Path) -> dict:
    manifest = json.loads((src / "manifest.json").read_text(encoding="utf-8"))
    return {"case": cmd["id"], "reference": "signoff-ref (golden-capture.yml)", "pdk": cmd["pdk"],
            "sources": manifest, "steps": [step["name"] for step in cmd["reference"]]}


def run_case(case_dir: Path, src: Path, out: Path, work: Path) -> list[dict]:
    cmd = json.loads((case_dir / "cmd.json").read_text(encoding="utf-8"))
    if not cmd.get("reference"):
        return []
    expected = out / case_dir.relative_to(REPO) / "expected"
    expected.mkdir(parents=True)
    case_work = work / cmd["id"]
    shutil.copytree(case_dir / "input", case_work / "input")
    results = [run_step(step, case_work, src, expected) for step in cmd["reference"]]
    (expected / "provenance.json").write_text(json.dumps(provenance(cmd, src), indent=2) + "\n", encoding="utf-8")
    return [{"case": cmd["id"], **r} for r in results]


def summary(results: list[dict]) -> str:
    lines = ["# signoff-ref", "", "| case | step | verdict | message |", "|---|---|---|---|"]
    for r in results:
        message = str(r.get("message", "")).replace("|", "\\|").replace("\n", " ")[:160]
        lines.append(f"| {r['case']} | {r['name']} | {r['verdict']} | {message} |")
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--src", type=Path, required=True, help="fetch.py's directory (repos, pdk, py, manifest.json)")
    parser.add_argument("--out", type=Path, required=True, help="the artifact directory (tests/golden/... paths)")
    parser.add_argument("--work", type=Path, required=True, help="scratch directory for the step runs")
    parser.add_argument("cases", nargs="*", type=Path, help="case directories (default: every TAPEOUT-SIGNOFF case)")
    args = parser.parse_args(argv)
    if not (args.src / "manifest.json").is_file():
        parser.error(f"{args.src} has no manifest.json (run fetch.py first)")
    cases = [c.resolve() for c in args.cases] or sorted(GOLDEN.glob("TAPEOUT-SIGNOFF-*"))
    results: list[dict] = []
    for case_dir in cases:
        results += run_case(case_dir, args.src.resolve(), args.out.resolve(), args.work.resolve())
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "summary.md").write_text(summary(results), encoding="utf-8")
    print(summary(results))
    return 1 if any(r["verdict"] == "error" for r in results) else 0


if __name__ == "__main__":
    sys.exit(main())

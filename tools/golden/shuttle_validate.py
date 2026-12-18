#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""The shuttle-validate step of golden-capture.yml (openspec/changes/m13-tapeout-shuttle design D13, tasks 5.4, 5.5).

Runs only in the capture image built with ``--build-arg WITH_PROGRAM_TOOLS=1``: the program tools are checked
out at their pins under ``/opt/programs`` (``tools/golden/pins.toml`` ``[program_tools.*]``) and listed in
``/opt/programs/versions.tsv``. Hefesto never links, ships or runs them (design D2). Program files are data:
they are read, and the program's own Python is run only here, with ``--network=none``.

    capture  [--programs DIR] [--out DIR] all | CASE_DIR...
        Captures the TAPEOUT-SHUTTLE cases whose shuttle.toml has ``status = "capture-r1"``
        (authoring/shuttle_cases.py) into ``<out>/<case dir>/expected/``: ``magic/`` (Magic at its pin),
        ``program/`` (the program tools) and ``shuttle-provenance.json``.
    validate --program tinytapeout|chipfoundry|waferspace|ihp --package DIR [--tech PDK] [--out FILE]
        Runs the program's precheck on a package folder and writes the normalised verdicts (JSON: the check
        names in the program's order and their verdicts; tool log noise is not kept). A tool whose
        dependencies the image lacks is reported ``not-run`` with the reason (R2 adds them, task 8.6).
    versions [--programs DIR]
        Prints each program tool's repository, commit and version.

Every output is deterministic for the same image: no wall clock (the capture time is SOURCE_DATE_EPOCH),
sorted listings, and GDS hashed after the ``gds-mod-dates`` mask.
"""
from __future__ import annotations

import argparse
import contextlib
import datetime as dt
import hashlib
import importlib.util
import json
import os
import runpy
import shutil
import subprocess
import sys
import tempfile
import textwrap
import tomllib
import xml.etree.ElementTree as ElementTree
from pathlib import Path

GOLDEN_TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(GOLDEN_TOOLS))

from compare.masks import apply_masks  # noqa: E402

REPO = GOLDEN_TOOLS.parents[1]
CASES_DIR = REPO / "tests" / "golden" / "TAPEOUT" / "cases"
PROGRAMS = Path("/opt/programs")
MAGIC_TIMEOUT_S = 300
TOOL_TIMEOUT_S = 1800

TT = "tt-support-tools"
# The prechecks' own Python environments (Q-TAPEOUT-101 (a), round 3): CPython 3.12 from
# python-build-standalone with one virtual environment per program and its pinned requirements.
TT_VENV = "venv-tt"
CF_VENV = "venv-cf"
OSMPW = "Open-Silicon-MPW"

SELECTION_START = '    project_cfg = yaml_data.get("project", {})'
SELECTION_END = '    logging.info(f"using def template {template_def}")'


class CaptureError(RuntimeError):
    """A capture step failed; the message names the case and the step."""


# --- program tools ----------------------------------------------------------------------------------------

def read_versions(programs: Path) -> dict[str, dict[str, str]]:
    """``versions.tsv`` of the image: name, repository, commit, version per line."""
    out = {}
    for line in (programs / "versions.tsv").read_text(encoding="utf-8").splitlines():
        name, repo, commit, version = line.split("\t")
        out[name] = {"repo": repo, "commit": commit, "version": version}
    return out


def load_yaml():
    try:
        import yaml  # PyYAML: python3-yaml of the image's APT snapshot
    except ImportError as exc:  # pragma: no cover - the image has it
        raise CaptureError("PyYAML is missing (python3-yaml of the program-tools stage)") from exc
    return yaml


def tt_module(programs: Path, relpath: str) -> dict:
    """A tt-support-tools module run from its pinned file (its globals)."""
    return runpy.run_path(str(programs / TT / relpath))


def selection_block(precheck_py: Path) -> str:
    """The template-selection lines of tt-support-tools ``precheck.py`` main(), as the program has them."""
    lines = precheck_py.read_text(encoding="utf-8").splitlines()
    try:
        start, end = lines.index(SELECTION_START), lines.index(SELECTION_END)
    except ValueError as exc:
        raise CaptureError(f"{precheck_py}: the template selection lines were not found") from exc
    return textwrap.dedent("\n".join(lines[start:end])) + "\n"


def run_selection(programs: Path, yaml_data: dict, tech: str) -> dict:
    """The program's own selection on ``yaml_data``: the template path (relative to the repository) or the
    PrecheckFailure message."""
    precheck_dir = programs / TT / "precheck"
    failure = runpy.run_path(str(precheck_dir / "precheck_failure.py"))["PrecheckFailure"]
    namespace = {"yaml_data": yaml_data, "tech": tech, "os": os, "PrecheckFailure": failure}
    with contextlib.chdir(precheck_dir):
        try:
            exec(compile(selection_block(precheck_dir / "precheck.py"), "precheck.py:selection", "exec"), namespace)
        except failure as exc:
            return {"tech": tech, "error": str(exc)}
        path = namespace["template_def"]
        exists = os.path.exists(path)
    return {"tech": tech, "template_def": os.path.normpath(os.path.join("precheck", path)), "exists": exists}


def project_info_verdict(programs: Path, yaml_data: dict, tile_sizes: dict) -> dict:
    """tt-support-tools' project loader (project.py: ``ProjectInfo(yaml.safe_load(fh), tile_sizes)``)."""
    module = tt_module(programs, "project_info.py")
    try:
        info = module["ProjectInfo"](yaml_data, tile_sizes)
    except module["ProjectYamlError"] as exc:
        return {"verdict": "rejected", "errors": list(exc.errors)}
    return {"verdict": "accepted", "top_module": info.top_module, "tiles": getattr(info, "tiles", None)}


def tile_sizes(programs: Path, tech: str) -> dict:
    return load_yaml().safe_load((programs / TT / "tech" / tech / "tile_sizes.yaml").read_text(encoding="utf-8"))


# --- capture context --------------------------------------------------------------------------------------

class Capture:
    """One case's capture: a scratch copy of input/, the outputs collected under expected/."""

    def __init__(self, case_dir: Path, programs: Path, out_root: Path, scratch: Path):
        self.case_dir = case_dir
        self.manifest = tomllib.loads((case_dir / "shuttle.toml").read_text(encoding="utf-8"))
        self.programs = programs
        self.out = out_root / case_dir.resolve().relative_to(REPO) / "expected"
        self.log_dir = out_root / "logs" / self.manifest["id"]
        self.work = scratch / self.manifest["id"]
        shutil.copytree(case_dir / "input", self.work)
        self.outputs: dict[str, bytes] = {}
        self.tools: set[str] = set()

    def input_json(self, name: str):
        return json.loads((self.case_dir / "input" / name).read_text(encoding="utf-8"))

    def put(self, relpath: str, data: bytes) -> None:
        self.outputs[relpath] = data

    def put_json(self, relpath: str, value) -> None:
        self.put(relpath, (json.dumps(value, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))

    def program_file(self, tool: str, relpath: str) -> Path:
        self.tools.add(tool)
        return self.programs / tool / relpath

    def magic(self, script: str) -> None:
        """Magic at its pin, as the LEFDEF cases run it: ``magic -dnull -noconsole -norc <script>``; the script
        loads ``shuttle130.tech`` itself (``tech load ... -noprompt``). The console goes to ``logs/`` beside the
        expected trees (informative, not compared)."""
        self.tools.add("magic")
        argv = ["magic", "-dnull", "-noconsole", "-norc", script]
        log = self.log_dir / f"{script}.log"
        log.parent.mkdir(parents=True, exist_ok=True)
        try:
            run = subprocess.run(argv, cwd=self.work, stdin=subprocess.DEVNULL, capture_output=True,
                                 timeout=MAGIC_TIMEOUT_S, check=False)
        except subprocess.TimeoutExpired as exc:
            log.write_bytes((exc.stdout or b"") + b"\n--- stderr ---\n" + (exc.stderr or b""))
            raise CaptureError(f"{self.manifest['id']}: {script} timed out (see logs/)") from exc
        log.write_bytes(run.stdout + b"\n--- stderr ---\n" + run.stderr)
        if b"was missing from" in run.stderr:
            raise CaptureError(f"{self.manifest['id']}: the case technology did not load completely (see logs/)")
        if run.returncode != 0:
            raise CaptureError(f"{self.manifest['id']}: {' '.join(argv)} exited {run.returncode}: "
                               f"{run.stderr.decode(errors='replace')[-800:]}")

    def collect(self, name: str, dest: str) -> None:
        path = self.work / name
        if not path.is_file():
            raise CaptureError(f"{self.manifest['id']}: {name} was not written")
        self.put(dest, path.read_bytes())

    def check_outputs(self) -> None:
        declared = {o["path"].removeprefix("expected/") for o in self.manifest.get("outputs", [])
                    if not o["path"].startswith("expected/hand/")}
        missing = declared - set(self.outputs)
        if missing:
            raise CaptureError(f"{self.manifest['id']}: declared outputs not captured: {sorted(missing)}")


def masked_sha256(case_manifest: dict, relpath: str, data: bytes) -> str:
    masks = next((o.get("masks", []) for o in case_manifest.get("outputs", [])
                  if o["path"] == f"expected/{relpath}"), [])
    return hashlib.sha256(apply_masks(data, masks)).hexdigest()


def provenance(cap: Capture, versions: dict, pins: dict) -> dict:
    tools = {}
    for tool in sorted(cap.tools):
        if tool == "magic":
            tools[tool] = {"repo": pins["tools"]["magic"]["repo"], "commit": pins["tools"]["magic"]["commit"]}
        else:
            tools[tool] = versions[tool]
    epoch = int(os.environ.get("SOURCE_DATE_EPOCH", "0"))
    return {
        "case": cap.manifest["id"], "captured_by": "tools/golden/shuttle_validate.py capture",
        "image": "hefesto-golden, --build-arg WITH_PROGRAM_TOOLS=1 (tools/golden/container/Containerfile)",
        "runner": "container --network=none", "env": {"TZ": "UTC", "LC_ALL": "C"},
        "captured_at": dt.datetime.fromtimestamp(epoch, dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "tools": tools,
        "outputs": {rel: masked_sha256(cap.manifest, rel, data) for rel, data in sorted(cap.outputs.items())},
    }


def write_capture(cap: Capture, versions: dict, pins: dict) -> None:
    for rel, data in cap.outputs.items():
        dest = cap.out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    text = json.dumps(provenance(cap, versions, pins), indent=2, sort_keys=False) + "\n"
    (cap.out / "shuttle-provenance.json").write_text(text, encoding="utf-8")


# --- the captures of round 1 ------------------------------------------------------------------------------

def def_head(text: str) -> str:
    """The program DEF's statements up to and including DIEAREA, then ``END DESIGN``. Magic 8.3.694 does not
    return from ``def read`` of the whole template on the case technology (it stops after COMPONENTS, captures
    of 2026-12-02), and the die area is all this case reads, so the PINS, NETS and SPECIALNETS sections are
    left out. The lines kept are the program's, unchanged."""
    lines = text.splitlines()
    end = next((i for i, line in enumerate(lines) if line.startswith("DIEAREA")), None)
    if end is None:
        raise CaptureError("template DEF without DIEAREA")
    return "\n".join(lines[:end + 1] + ["END DESIGN"]) + "\n"


def capture_02(cap: Capture) -> None:
    """Die area of the sky130A 1x1 and 2x2 blocks read by Magic; the tile table and layer data of tech_data.py."""
    for tiles in ("1x1", "2x2"):
        source = cap.program_file(TT, f"tech/sky130A/def/tt_block_{tiles}_pg.def")
        (cap.work / f"tt_block_{tiles}_pg.def").write_text(def_head(source.read_text(encoding="utf-8")),
                                                          encoding="utf-8")
        cap.magic(f"die_area_{tiles}.tcl")
        cap.collect(f"die_area_{tiles}.txt", f"magic/die_area_{tiles}.txt")
        if not cap.outputs[f"magic/die_area_{tiles}.txt"].startswith(b"tech shuttle130\n"):
            raise CaptureError(f"{cap.manifest['id']}: Magic did not load shuttle130.tech (see logs/)")
    data = runpy.run_path(str(cap.program_file(TT, "precheck/tech_data.py")))
    tech = "sky130A"
    cap.put_json("program/tech_data.json", {
        "tech": tech, "tile_sizes": tile_sizes(cap.programs, tech),
        "forbidden_layers": data["forbidden_layers"][tech], "boundary_layer": data["boundary_layer"][tech],
        "power_pins_layer": data["power_pins_layer"][tech],
        "power_pins_min_width_nm": data["power_pins_min_width"][tech],
        "valid_lef_port_layers": {k: list(v) for k, v in data["valid_lef_port_layers"][tech].items()},
    })


def capture_03(cap: Capture) -> None:
    yaml = load_yaml()
    cap.tools.add(TT)
    results = []
    for entry in cap.input_json("selection.json"):
        data = yaml.safe_load((cap.work / "selection" / entry["name"] / "info.yaml").read_text(encoding="utf-8"))
        results.append({"name": entry["name"]} | run_selection(cap.programs, data, entry["tech"]))
    cap.put_json("program/selection.json", results)


def capture_04(cap: Capture) -> None:
    yaml = load_yaml()
    cap.tools.add(TT)
    data = yaml.safe_load((cap.case_dir / "expected" / "hand" / "info.yaml").read_text(encoding="utf-8"))
    cap.put_json("program/safe_load.json", data)
    cap.put_json("program/loader.json", project_info_verdict(cap.programs, data, tile_sizes(cap.programs, "sky130A")))


def capture_05(cap: Capture) -> None:
    yaml = load_yaml()
    cap.tools.add(TT)
    sizes = tile_sizes(cap.programs, "sky130A")
    results = []
    for path in sorted((cap.work / "info").glob("*.yaml")):
        data = yaml.safe_load(path.read_text(encoding="utf-8"))
        entry = {"input": path.name, "loader": project_info_verdict(cap.programs, data, sizes)}
        selection = run_selection(cap.programs, data, "sky130A")
        if "error" in selection:
            entry["precheck_error"] = selection["error"]
        results.append(entry)
    cap.put_json("program/errors.json", results)


def capture_06(cap: Capture) -> None:
    cap.magic("write_views.tcl")
    if b"tech shuttle130" not in (cap.log_dir / "write_views.tcl.log").read_bytes():
        raise CaptureError(f"{cap.manifest['id']}: Magic did not load shuttle130.tech (see logs/)")
    for ext in ("gds", "lef"):
        cap.collect(f"tt_um_hefesto_inv.{ext}", f"magic/tt_um_hefesto_inv.{ext}")


def tree_listing(root: Path) -> str:
    """``d <path>/`` and ``f <sha256> <path>`` lines, sorted by path bytes."""
    lines = []
    for path in sorted(root.rglob("*"), key=lambda p: p.relative_to(root).as_posix().encode()):
        rel = path.relative_to(root).as_posix()
        if path.is_dir():
            lines.append(f"d {rel}/")
        else:
            lines.append(f"f {hashlib.sha256(path.read_bytes()).hexdigest()} {rel}")
    return "\n".join(lines) + "\n"


GEN_STRUCTURE_DRIVER = """\
import random, runpy, sys
random.randint = lambda low, high: {digits}
sys.argv = [{script!r}, *{args!r}]
try:
    runpy.run_path({script!r}, run_name="__main__")
except SystemExit as exc:
    sys.exit(exc.code)
"""


def capture_13(cap: Capture) -> None:
    """Open-Silicon-MPW gen_structure.py for IHP OPA with the digits 1234, offline (local fallbacks)."""
    spec = cap.input_json("gen_structure.json")
    tool = cap.work / "tool"
    tool.mkdir()
    for name in ("gen_structure.py", "ip-categories.json", "TRL-templates", "workflows"):
        source = cap.program_file(OSMPW, name)
        (shutil.copytree if source.is_dir() else shutil.copyfile)(source, tool / name)
    out = cap.work / "out"
    out.mkdir()
    driver = GEN_STRUCTURE_DRIVER.format(digits=int(spec["random_digits"]), script=str(tool / "gen_structure.py"),
                                         args=spec["argv"])
    run = subprocess.run([sys.executable, "-I", "-c", driver], cwd=out, capture_output=True,
                         timeout=TOOL_TIMEOUT_S, check=False)
    if run.returncode != 0:
        raise CaptureError(f"{cap.manifest['id']}: gen_structure.py exited {run.returncode}: "
                           f"{run.stderr.decode(errors='replace')[-800:]}")
    cap.put("program/tree.txt", tree_listing(out).encode("utf-8"))
    cap.collect("out/IHP__OPA1234/doc/info.json", "program/info.json")


def sorted_files(root: Path) -> list[str]:
    return sorted((p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file()), key=str.encode)


def capture_14(cap: Capture) -> None:
    """coreutils sha256sum over the sorted file list of the hand-assembled package."""
    package = cap.work / "package"
    files = [f for f in sorted_files(package) if f != "MANIFEST.sha256"]
    run = subprocess.run(["sha256sum", "--", *files], cwd=package, capture_output=True, check=True,
                         env={"LC_ALL": "C", "PATH": os.environ.get("PATH", "/usr/bin:/bin")})
    cap.tools.add("coreutils")
    cap.put("program/MANIFEST.sha256", run.stdout)


CAPTURES = {"TAPEOUT-SHUTTLE-02": capture_02, "TAPEOUT-SHUTTLE-03": capture_03, "TAPEOUT-SHUTTLE-04": capture_04,
            "TAPEOUT-SHUTTLE-05": capture_05, "TAPEOUT-SHUTTLE-06": capture_06, "TAPEOUT-SHUTTLE-13": capture_13,
            "TAPEOUT-SHUTTLE-14": capture_14}


def capture_cases(case_dirs: list[Path], programs: Path, out_root: Path) -> int:
    versions = read_versions(programs)
    versions["coreutils"] = coreutils_version()
    pins = tomllib.loads((GOLDEN_TOOLS / "pins.toml").read_text(encoding="utf-8"))
    failures = 0
    with tempfile.TemporaryDirectory(prefix="shuttle-capture-") as scratch:
        for case_dir in case_dirs:
            failures += not capture_one(case_dir, programs, out_root, Path(scratch), versions, pins)
    return 1 if failures else 0


def capture_one(case_dir: Path, programs: Path, out_root: Path, scratch: Path, versions: dict, pins: dict) -> bool:
    cap = Capture(case_dir, programs, out_root, scratch)
    case_id = cap.manifest["id"]
    if cap.manifest.get("status") != "capture-r1" or case_id not in CAPTURES:
        print(f"{case_id}: skipped (status {cap.manifest.get('status')})")
        return True
    try:
        CAPTURES[case_id](cap)
        cap.check_outputs()
    except (CaptureError, subprocess.SubprocessError, OSError) as exc:
        print(f"{case_id}: error: {exc}", file=sys.stderr)
        return False
    write_capture(cap, versions, pins)
    print(f"{case_id}: captured {len(cap.outputs)} output(s)")
    return True


def coreutils_version() -> dict[str, str]:
    try:
        first = subprocess.run(["sha256sum", "--version"], capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return {"repo": "coreutils", "commit": "", "version": "unknown"}
    return {"repo": "https://www.gnu.org/software/coreutils/", "commit": "", "version": first.splitlines()[0]}


def select_cases(args: list[str]) -> list[Path]:
    if args == ["all"]:
        return sorted(p.parent for p in CASES_DIR.glob("TAPEOUT-SHUTTLE-*/shuttle.toml"))
    return [Path(a) for a in args]


# --- validate: program prechecks on a package ---------------------------------------------------------------

def normalise_tt_results(xml_text: str) -> list[dict]:
    """tt-support-tools ``reports/results.xml``: one verdict per testcase, in the program's order."""
    root = ElementTree.fromstring(xml_text)
    return [{"check": case.get("name"), "verdict": "fail" if case.find("error") is not None else "pass"}
            for case in root.iter("testcase")]


def normalise_cf_project(json_text: str) -> list[dict]:
    """cf-precheck ``.cf/project.json``: ``precheck.checks`` in run order (pass, fail, skip...)."""
    checks = json.loads(json_text).get("precheck", {}).get("checks", {})
    return [{"check": name, "verdict": str(entry.get("status", "unknown"))} for name, entry in checks.items()]


def missing_modules(names: tuple[str, ...], python: Path | None = None) -> list[str]:
    """The modules of `names` the interpreter cannot import (this one, or `python` in a subprocess)."""
    if python is None:
        return [name for name in names if importlib.util.find_spec(name.split(".")[0]) is None]
    if not python.is_file():
        return list(names)
    missing = []
    for name in names:
        probe = subprocess.run([str(python), "-I", "-c", f"import {name}"], capture_output=True, timeout=120,
                               check=False)
        if probe.returncode != 0:
            missing.append(name)
    return missing


def venv_python(programs: Path, venv: str) -> Path:
    return programs / venv / "bin" / "python3"


def not_run(check: str, reason: str) -> dict:
    return {"check": check, "verdict": "not-run", "reason": reason}


def tt_package_top(package: Path) -> tuple[dict, str]:
    yaml = load_yaml()
    data = yaml.safe_load((package / "info.yaml").read_text(encoding="utf-8"))
    return data, data.get("project", {}).get("top_module", "")


def validate_tinytapeout(package: Path, programs: Path, tech: str) -> list[dict]:
    data, top = tt_package_top(package)
    loader = project_info_verdict(programs, data, tile_sizes(programs, tech))
    selection = run_selection(programs, data, tech)
    verdicts = [{"check": "info.yaml loader", "verdict": "pass" if loader["verdict"] == "accepted" else "fail"},
                {"check": "template selection", "verdict": "fail" if "error" in selection else "pass"}]
    python = venv_python(programs, TT_VENV)
    missing = missing_modules(("gdstk", "klayout.db", "yaml"), python)
    if missing:
        return verdicts + [not_run("precheck.py", f"missing Python modules {missing} in {python} (task 8.6)")]
    return verdicts + run_tt_precheck(package, programs, tech, top, python)


def run_tt_precheck(package: Path, programs: Path, tech: str, top: str, python: Path) -> list[dict]:
    """The full tt-support-tools precheck, from a writable copy (it writes precheck/reports/)."""
    with tempfile.TemporaryDirectory(prefix="tt-precheck-") as scratch:
        tree = Path(scratch) / TT
        shutil.copytree(programs / TT, tree, ignore=shutil.ignore_patterns(".git"))
        (tree / "precheck" / "reports").mkdir(exist_ok=True)
        gds = package.resolve() / "gds" / f"{top}.gds"
        run = subprocess.run([str(python), "precheck.py", "--gds", str(gds), "--tech", tech], cwd=tree / "precheck",
                             capture_output=True, text=True, timeout=TOOL_TIMEOUT_S, check=False)
        report = tree / "precheck" / "reports" / "results.xml"
        if not report.is_file():
            tail = (run.stderr or run.stdout).strip().splitlines()[-1:] or ["no output"]
            return [not_run("precheck.py", f"no reports/results.xml written (exit {run.returncode}: {tail[0]})")]
        return normalise_tt_results(report.read_text(encoding="utf-8"))


def validate_chipfoundry(package: Path, programs: Path, tech: str) -> list[dict]:
    del tech
    tool = programs / CF_VENV / "bin" / "cf-precheck"
    if not tool.is_file():
        return [not_run("cf-precheck", f"{tool} is not installed (task 8.6)")]
    subprocess.run([str(tool), "-i", str(package), "-p", os.environ.get("PDK_PATH", ""),
                    "-c", str(programs / "caravel")], capture_output=True, timeout=TOOL_TIMEOUT_S, check=False)
    project = package / ".cf" / "project.json"
    if not project.is_file():
        return [not_run("cf-precheck", "no .cf/project.json written")]
    return normalise_cf_project(project.read_text(encoding="utf-8"))


def validate_pending(program: str):
    def run(package: Path, programs: Path, tech: str) -> list[dict]:
        del package, programs, tech
        return [not_run(program, "the run of this program is added in R2 (task 8.6)")]
    return run


# gf180mcu-precheck runs LibreLane steps (`from librelane...`): it needs the LibreLane image, not a
# virtual environment (round 3 note, task 8.6).
VALIDATORS = {"tinytapeout": validate_tinytapeout, "chipfoundry": validate_chipfoundry,
              "waferspace": validate_pending("gf180mcu-precheck"), "ihp": validate_pending("Open-Silicon-MPW")}


def validate(program: str, package: Path, programs: Path, tech: str) -> dict:
    verdicts = VALIDATORS[program](package, programs, tech)
    return {"program": program, "tech": tech, "package": package.name, "verdicts": verdicts}


# --- command line -----------------------------------------------------------------------------------------

def parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    sub = parser.add_subparsers(dest="command", required=True)
    capture = sub.add_parser("capture", help="capture the round-1 TAPEOUT-SHUTTLE cases")
    capture.add_argument("cases", nargs="+", help="'all' or case directories")
    capture.add_argument("--programs", type=Path, default=PROGRAMS)
    capture.add_argument("--out", type=Path, default=REPO, help="root of the expected/ trees written")
    check = sub.add_parser("validate", help="run a program's precheck on a package folder")
    check.add_argument("--program", choices=sorted(VALIDATORS), required=True)
    check.add_argument("--package", type=Path, required=True)
    check.add_argument("--tech", default="sky130A")
    check.add_argument("--programs", type=Path, default=PROGRAMS)
    check.add_argument("--out", type=Path, help="JSON file (default: standard output)")
    versions = sub.add_parser("versions", help="print the program tools' pins")
    versions.add_argument("--programs", type=Path, default=PROGRAMS)
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if args.command == "versions":
        for name, pin in read_versions(args.programs).items():
            print(f"{name}\t{pin['repo']}\t{pin['commit']}\t{pin['version']}")
        return 0
    if args.command == "capture":
        return capture_cases(select_cases(args.cases), args.programs, args.out)
    result = json.dumps(validate(args.program, args.package, args.programs, args.tech), indent=2) + "\n"
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(result, encoding="utf-8")
    else:
        sys.stdout.write(result)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

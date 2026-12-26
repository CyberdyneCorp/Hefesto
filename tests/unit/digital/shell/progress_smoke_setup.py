#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Set-up of the desktop smoke test that renders the flow progress view.

openspec/changes/m10-digital-flow task 10.4 (round 4). Builds, under OUT:

- ``project/spm``: the design of golden case DF-RUN-07 (``config.json``, ``src/spm.v``);
- ``pdks``: its PDK store (sky130A through ciel);
- ``scenario.json``: a fake ``librelane`` scenario that runs 20 steps of 0.5 s;
- the user preferences the desktop loads at startup (``state/hefesto/preferences.json`` on
  Linux, where ``XDG_STATE_HOME`` is OUT/state; under OUT/home on macOS): the fake registered as installation ``fake`` by
  ``hefesto-cli -c "flow install add …"`` (its version queried, 3.0.17) and the consent of an
  earlier session for that version and the design directory, so ``flow run`` starts without a
  dialog (a scripted capture answers dialogs with their default, "no").

Usage: progress_smoke_setup.py SOURCE_DIR OUT HEFESTO_CLI
"""

from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
from pathlib import Path


def main(argv: list[str]) -> int:
    if len(argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    source, out, cli = Path(argv[1]), Path(argv[2]), argv[3]
    case = source / "tests" / "golden" / "DIGITAL" / "cases" / "DF-RUN-07" / "input"
    shutil.rmtree(out, ignore_errors=True)
    shutil.copytree(case / "design", out / "project" / "spm")
    shutil.copytree(case / "pdks", out / "pdks", symlinks=True)
    scenario = out / "scenario.json"
    scenario.write_text(json.dumps({"steps": 20, "step_delay": 0.5}) + "\n")
    state = out / "state"
    env = dict(os.environ, HOME=str(out / "home"), XDG_STATE_HOME=str(state))
    (out / "home").mkdir(parents=True)
    fake = source / "tools" / "golden" / "fake_librelane" / "fake_librelane.py"
    command = f"flow install add fake native {fake} -env FAKE_LIBRELANE_SCENARIO={scenario}"
    subprocess.run([cli, "--no-log", "-c", command], env=env, check=True)
    # platform::default_storage_dir()
    if sys.platform == "darwin":
        preferences = out / "home" / "Library" / "Application Support" / "Hefesto" / "preferences.json"
    else:
        preferences = state / "hefesto" / "preferences.json"
    settings = json.loads(preferences.read_text())
    design = os.path.realpath(out / "project" / "spm")
    settings["flow-consent"] = json.dumps({design: ["3.0.17"]}, separators=(",", ":"))
    preferences.write_text(json.dumps(settings, indent=2) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Runs one program-precheck check in KLayout's Python (``klayout -b -r kl_check.py -rd spec=<json>``).

Part of the CI-only ``signoff-ref`` capture (m13-tapeout-signoff design D12, task 6.2); ``run.py`` writes the
spec and reads the result. The precheck sources are read-only references run here as they are (licence
boundary, design D2): nothing of them is copied into Hefesto.

The spec (JSON) names:

* ``kind``: ``python`` (import ``module`` and call ``function(*args)``) or ``python-script`` (run ``script``
  as ``__main__`` with ``argv``, the wafer.space click commands);
* ``args``: strings, booleans, numbers, or ``{"path": "<p>"}`` for a ``pathlib.Path``;
* ``patch``: module attributes set after import (tt's ``REPORTS_PATH``);
* ``paths``: directories put first on ``sys.path`` (the module's directory, the pinned wheels, gdstk);
* ``result``: where the result JSON goes.

The result: ``verdict`` ``pass`` (returned normally, ``True`` or ``None``; script exit status 0), ``fail``
(``PrecheckFailure`` raised, ``False`` returned, non-zero script exit) or ``error`` (any other exception),
the exception's message, the returned value, the exit status, the log records and the captured output.

The tt precheck imports ``klayout.db`` and ``klayout.rdb``, the names of KLayout's standalone Python
package; inside the application the same classes are the ``pya`` module, so they are aliased when the
package is not importable.
"""
from __future__ import annotations

import contextlib
import importlib.util
import io
import json
import logging
import runpy
import sys
import types
from pathlib import Path


def alias_klayout_package() -> None:
    try:
        import klayout.db  # noqa: F401
        import klayout.rdb  # noqa: F401
    except ImportError:
        import pya
        package = types.ModuleType("klayout")
        package.__path__ = []
        package.db = package.rdb = package.lay = pya
        sys.modules.update({"klayout": package, "klayout.db": pya, "klayout.rdb": pya, "klayout.lay": pya})


def convert(arg):
    return Path(arg["path"]) if isinstance(arg, dict) and "path" in arg else arg


class Records(logging.Handler):
    def __init__(self) -> None:
        super().__init__(logging.DEBUG)
        self.lines: list[str] = []

    def emit(self, record: logging.LogRecord) -> None:
        self.lines.append(f"{record.levelname} {record.getMessage()}")


def load_module(path: str):
    spec = importlib.util.spec_from_file_location(Path(path).stem, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


def call_function(spec: dict) -> dict:
    module = load_module(spec["module"])
    for name, value in spec.get("patch", {}).items():
        setattr(module, name, value)
    returned = getattr(module, spec["function"])(*(convert(a) for a in spec.get("args", [])))
    verdict = "fail" if returned is False else "pass"
    return {"verdict": verdict, "return": returned if isinstance(returned, (bool, int, str, type(None))) else repr(returned)}


def run_script(spec: dict) -> dict:
    sys.argv = [spec["script"], *spec.get("argv", [])]
    try:
        runpy.run_path(spec["script"], run_name="__main__")
    except SystemExit as stop:
        code = stop.code if isinstance(stop.code, int) else (0 if stop.code is None else 1)
        return {"verdict": "pass" if code == 0 else "fail", "exit_code": code}
    return {"verdict": "pass", "exit_code": 0}


def outcome_of_exception(error: BaseException) -> dict:
    name = type(error).__name__
    verdict = "fail" if name == "PrecheckFailure" else "error"
    return {"verdict": verdict, "exception_type": name, "message": str(error)}


def run(spec: dict) -> dict:
    for path in reversed(spec.get("paths", [])):
        sys.path.insert(0, path)
    handler = Records()
    root = logging.getLogger()
    root.addHandler(handler)
    root.setLevel(logging.DEBUG)
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        try:
            result = run_script(spec) if spec["kind"] == "python-script" else call_function(spec)
        except BaseException as error:  # noqa: BLE001 - every outcome of the reference is recorded
            result = outcome_of_exception(error)
    root.removeHandler(handler)
    result.update({"log": handler.lines, "stdout": out.getvalue(), "stderr": err.getvalue()})
    return result


def main(spec_path: str) -> None:
    sys.dont_write_bytecode = True
    spec = json.loads(Path(spec_path).read_text(encoding="utf-8"))
    alias_klayout_package()
    result = run(spec)
    Path(spec["result"]).write_text(json.dumps(result, indent=2, sort_keys=True, default=repr) + "\n",
                                    encoding="utf-8")


main(globals()["spec"])  # `-rd spec=<path>` defines the global `spec` in KLayout's Python

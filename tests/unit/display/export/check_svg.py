# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Well-formedness of every SVG the view-export unit tests write.

[cap:hefesto-rendering][req:View export to SVG and PNG]

Usage: check_svg.py <hefesto_display_export_tests> <svg-dir>

Runs the test executable with HEFESTO_EXPORT_SVG_OUT=<svg-dir> (it saves
each SVG it exports there) into an emptied directory, then parses every saved document with
xml.etree: the root must be an SVG 1.1 <svg> element whose width and height
are positive integers matching its viewBox, and no element may be a script
or carry an external reference. Owner: EXPORT
(openspec/changes/m10-plot-route tasks 8.1).
"""

import os
import pathlib
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET

SVG = "{http://www.w3.org/2000/svg}"


def check(path: pathlib.Path) -> list[str]:
    errors = []
    try:
        root = ET.parse(path).getroot()
    except ET.ParseError as error:
        return [f"{path.name}: not well formed: {error}"]
    if root.tag != SVG + "svg" or root.get("version") != "1.1":
        errors.append(f"{path.name}: root is {root.tag} version {root.get('version')}")
    width, height = root.get("width", ""), root.get("height", "")
    if not (width.isdigit() and height.isdigit() and int(width) > 0 and int(height) > 0):
        errors.append(f"{path.name}: width/height {width!r} x {height!r}")
    elif root.get("viewBox") != f"0 0 {width} {height}":
        errors.append(f"{path.name}: viewBox {root.get('viewBox')!r}")
    for element in root.iter():
        if element.tag == SVG + "script":
            errors.append(f"{path.name}: script element")
        for name, value in element.attrib.items():
            if name.endswith("href") or ("url(" in value and not value.startswith("url(#")):
                errors.append(f"{path.name}: external reference {name}={value!r}")
    return errors


def main() -> int:
    tests, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    shutil.rmtree(out, ignore_errors=True)
    env = dict(os.environ, HEFESTO_EXPORT_SVG_OUT=str(out))
    run = subprocess.run([str(tests)], capture_output=True, text=True, check=False, env=env)
    if run.returncode != 0:
        print(run.stdout[-4000:], run.stderr[-4000:])
        return 1
    documents = sorted(out.glob("*.svg"))
    if not documents:
        print(f"no SVG written under {out}")
        return 1
    errors = [e for path in documents for e in check(path)]
    for error in errors:
        print(error)
    print(f"{len(documents)} SVG documents checked, {len(errors)} problems")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())

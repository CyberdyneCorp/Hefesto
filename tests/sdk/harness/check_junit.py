#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""JUnit schema check of hefesto-plugin-test --junit (m13-plugins task 16.2).

Validates <junit.xml> against <junit.xsd> with xmllint when it is installed, and always checks the counts the
schema cannot express: each suite's tests/failures/errors equal its testcases' failure and error elements, and
the totals of <testsuites> equal the sums of its suites.

Usage: check_junit.py <junit.xml> <junit.xsd>
"""
from __future__ import annotations

import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET


def counts_problems(root: ET.Element) -> list[str]:
    problems = []
    if root.tag != "testsuites":
        return [f"root element is <{root.tag}>, expected <testsuites>"]
    totals = {"tests": 0, "failures": 0, "errors": 0}
    for suite in root.findall("testsuite"):
        cases = suite.findall("testcase")
        actual = {"tests": len(cases),
                  "failures": sum(1 for c in cases if c.find("failure") is not None),
                  "errors": sum(1 for c in cases if c.find("error") is not None)}
        for key, value in actual.items():
            if int(suite.get(key, "-1")) != value:
                problems.append(f"testsuite {suite.get('name')}: {key}={suite.get(key)}, counted {value}")
            totals[key] += value
    for key, value in totals.items():
        if int(root.get(key, "-1")) != value:
            problems.append(f"testsuites: {key}={root.get(key)}, counted {value}")
    return problems


def main(argv: list[str]) -> int:
    xml_path, xsd_path = argv
    problems = counts_problems(ET.parse(xml_path).getroot())
    xmllint = shutil.which("xmllint")
    if xmllint:
        run = subprocess.run([xmllint, "--noout", "--schema", xsd_path, xml_path], capture_output=True, text=True)
        if run.returncode != 0:
            problems.append(run.stderr.strip())
    else:
        print("xmllint not found: schema validation skipped, counts checked")
    print("\n".join(problems) or f"{xml_path}: valid")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

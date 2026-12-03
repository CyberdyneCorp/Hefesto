# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Validate a sign-off results.xml against the JUnit XML schema.

The schema is the common Jenkins/Ant JUnit layout (testsuites > testsuite
> properties? testcase* with at most one of error, failure, skipped, plus
system-out/system-err), checked structurally with the standard library so
that CI needs no extra package. Also checks the Q-TAPEOUT-66 counts: the
suite's `tests`, `errors` and `skipped` equal the testcases' children.

Usage: python3 junit_check.py results.xml
Owner: REPORT (m13-tapeout-signoff task 5.2).
"""

import re
import sys
import xml.etree.ElementTree as ET

NUMBER = re.compile(r"^[0-9]+(\.[0-9]+)?$")
COUNTS = ("tests", "failures", "errors", "skipped")
CASE_CHILDREN = {"properties", "error", "failure", "skipped", "system-out", "system-err"}


def fail(message):
    raise SystemExit(f"results.xml is not valid JUnit: {message}")


def check_properties(node):
    for prop in node:
        if prop.tag != "property" or "name" not in prop.attrib or "value" not in prop.attrib:
            fail(f"bad property {ET.tostring(prop)!r}")


def check_case(case):
    for attr in ("name", "classname", "time"):
        if attr not in case.attrib:
            fail(f"testcase without {attr}")
    if not NUMBER.match(case.attrib["time"]):
        fail("testcase time is not a number")
    tags = [child.tag for child in case]
    if not set(tags) <= CASE_CHILDREN:
        fail(f"unexpected testcase children {tags}")
    if sum(tags.count(t) for t in ("error", "failure", "skipped")) > 1:
        fail("more than one of error, failure, skipped")
    for child in case:
        if child.tag == "properties":
            check_properties(child)
        if child.tag == "error" and "message" not in child.attrib:
            fail("error without message")
    return tags


def check_suite(suite):
    for attr in ("name",) + COUNTS:
        if attr not in suite.attrib:
            fail(f"testsuite without {attr}")
    seen = {"tests": 0, "failures": 0, "errors": 0, "skipped": 0}
    for child in suite:
        if child.tag == "properties":
            check_properties(child)
        elif child.tag == "testcase":
            tags = check_case(child)
            seen["tests"] += 1
            seen["errors"] += tags.count("error")
            seen["failures"] += tags.count("failure")
            seen["skipped"] += tags.count("skipped")
        else:
            fail(f"unexpected testsuite child {child.tag}")
    for attr in COUNTS:
        if int(suite.attrib[attr]) != seen[attr]:
            fail(f"testsuite {attr}={suite.attrib[attr]} but {seen[attr]} found")
    return seen


def main(path):
    root = ET.parse(path).getroot()
    if root.tag != "testsuites":
        fail("root is not testsuites")
    suites = [child for child in root if child.tag == "testsuite"]
    if len(suites) != len(root) or not suites:
        fail("testsuites must hold testsuite elements only")
    total = {"tests": 0, "failures": 0, "errors": 0, "skipped": 0}
    for suite in suites:
        for key, value in check_suite(suite).items():
            total[key] += value
    for attr in COUNTS:
        if attr in root.attrib and int(root.attrib[attr]) != total[attr]:
            fail(f"testsuites {attr} disagrees with its suites")
    print(f"{path}: valid JUnit ({total['tests']} testcases, {total['errors']} errors)")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    main(sys.argv[1])

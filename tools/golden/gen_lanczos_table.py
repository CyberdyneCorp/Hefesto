#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Generate src/core/src/plot/pnm/lanczos_table.inc (m10-plot-route task 7.1, Q-MISC-54).

Magic's PNM plot antialiases with a Lanczos kernel table that PlotPNMTechInit fills
at start-up from the C library's ``sin`` (plot/plotPNM.c lanczos_kernel):

    x = (double)i / (double)n;
    return (float)(sin(PI * x) / (PI * x)) * (sin(PI * 0.5 * x) / (PI * 0.5 * x));

with PI = 3.14159265 and n = LANCZOS_KERNEL_SIZE = 1024. The writer only ever reads
entries 0..1023 (the kernel step is capped at 1023), so the table holds the
1024 + 1 entries i = 0..1024. Hefesto does not call the platform's ``sin``: the
values a glibc build of Magic computes are generated once, here, by compiling that
formula in C inside the golden capture image (the glibc Magic's captures ran with)
and are committed as a table of hexadecimal float literals, so PNM output is the
same on every platform.

Run it in the capture image (golden-capture.yml, dispatch input ``lanczos-table``):

    python3 tools/golden/gen_lanczos_table.py --output lanczos_table.inc

It needs a C compiler (``cc``) and the C library whose ``sin`` is wanted; the
generated file names the generator and that C library's version in its header.
"""

from __future__ import annotations

import argparse
import os
import pathlib
import subprocess
import sys
import tempfile

KERNEL_SIZE = 1024

# The formula exactly as plot/plotPNM.c writes it (types, literal and operation
# order included). -O0 -fno-builtin keeps the calls to the library's sin, and
# -ffp-contract=off keeps the products and quotients separately rounded.
C_SOURCE = r"""
#include <math.h>
#include <stdio.h>
#ifdef __GLIBC__
#include <gnu/libc-version.h>
#endif

#define LANCZOS_KERNEL_SIZE 1024
#define PI 3.14159265

static float lanczos_kernel(int i, int n)
{
    double x;
    if (i == 0)
        return (float)1.0;
    else
        x = (double)i / (double)n;
    return (float)(sin(PI * x) / (PI * x)) * (sin(PI * 0.5 * x) / (PI * 0.5 * x));
}

int main(void)
{
    int i;
#ifdef __GLIBC__
    printf("libc glibc %s\n", gnu_get_libc_version());
#else
    printf("libc unknown\n");
#endif
    for (i = 0; i <= LANCZOS_KERNEL_SIZE; i++)
        printf("%d %a\n", i, (double)lanczos_kernel(i, LANCZOS_KERNEL_SIZE));
    return 0;
}
"""

HEADER = """\
// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// GENERATED FILE - do not edit. Generator: tools/golden/gen_lanczos_table.py
// C library: {libc}
// Compiler: {compiler}
//
// The Lanczos kernel of Magic's PNM plot (plot/plotPNM.c lanczos_kernel,
// PI = 3.14159265, LANCZOS_KERNEL_SIZE = 1024), entries i = 0..1024, as a glibc
// build of Magic 8.3.694 computes them (capability plot-output "Plot output
// safety and limits", Q-MISC-54). Included by plot/pnm/lanczos.cpp.
//
// Owner: PNM (openspec/changes/m10-plot-route/design.md D9).
"""


def _compile_and_run(work: pathlib.Path, cc: str) -> list[str]:
    src = work / "lanczos.c"
    exe = work / "lanczos"
    src.write_text(C_SOURCE, encoding="utf-8")
    subprocess.run(
        [cc, "-std=gnu99", "-O0", "-fno-builtin", "-ffp-contract=off", "-o", str(exe), str(src), "-lm"],
        check=True,
    )
    result = subprocess.run([str(exe)], check=True, capture_output=True, text=True)
    return result.stdout.splitlines()


def _compiler_version(cc: str) -> str:
    result = subprocess.run([cc, "--version"], check=True, capture_output=True, text=True)
    return result.stdout.splitlines()[0].strip()


def render(lines: list[str], compiler: str) -> str:
    """The .inc text from the C program's output."""
    libc = lines[0].removeprefix("libc ").strip()
    values = []
    for expected, line in enumerate(lines[1:]):
        index, literal = line.split()
        if int(index) != expected:
            raise ValueError(f"entry {expected}: unexpected line {line!r}")
        values.append(literal + "f")
    if len(values) != KERNEL_SIZE + 1:
        raise ValueError(f"{len(values)} entries, expected {KERNEL_SIZE + 1}")
    out = [HEADER.format(libc=libc, compiler=compiler)]
    for start in range(0, len(values), 4):
        out.append("    " + ", ".join(values[start : start + 4]) + ",\n")
    return "".join(out)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--output", required=True, type=pathlib.Path, help="the .inc file to write")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"), help="C compiler (default: $CC or cc)")
    args = parser.parse_args(argv)
    with tempfile.TemporaryDirectory() as tmp:
        lines = _compile_and_run(pathlib.Path(tmp), args.cc)
    text = render(lines, _compiler_version(args.cc))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(text, encoding="utf-8")
    print(f"wrote {args.output}: {lines[0]}, {KERNEL_SIZE + 1} entries")
    return 0


if __name__ == "__main__":
    sys.exit(main())

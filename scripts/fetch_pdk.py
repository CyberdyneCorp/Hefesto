#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Fetch the pinned reference data of the PDK and Magic-reference tests.

All data is gitignored and never committed (design D1, D8, D9 of
openspec/changes/m1-core-viewer; design D15 of openspec/changes/m3-drc and of
openspec/changes/m4-scripting).

PDK data sets, each a subset of one ciel release installed into
``<root>/ciel/<family>/versions/<pin>/`` by Hefesto's own PDK manager
(``hefesto-cli -c "pdk install ... -only ..."``):

``sky130``    open_pdks 5740c4a8, release ``sky130-5740c4a8...`` (stands in for the spec pin c6df28c1)
                sky130A/libs.tech/magic/                     tech files, startup file, device scripts
                sky130A/libs.ref/sky130_fd_sc_hd/mag/        standard cells
                sky130A/libs.ref/sky130_fd_pr/mag/           fixed-layout devices (PCell `nocell` cells)
              148 MB downloaded (common 6.6 MB, sky130_fd_sc_hd 127 MB, sky130_fd_pr 14 MB), 15 MB kept.
``gf180mcu``  open_pdks 5740c4a8, release ``gf180mcu-5740c4a8...`` (stands in for c6df28c1)
                gf180mcuD/libs.tech/magic/
                gf180mcuD/libs.ref/gf180mcu_fd_sc_mcu7t5v0/mag/
                gf180mcuD/libs.ref/gf180mcu_fd_pr/mag/       fixed-layout devices (PCell `nocell` cells)
              350 MB downloaded (common 170 MB, 7t5v0 180 MB, gf180mcu_fd_pr 0.05 MB), 3.4 MB kept.
``ihp``       IHP-Open-PDK 5e6d592e, release ``ihp-sg13g2-5e6d592e...``
                ihp-sg13g2/libs.tech/magic/
              435 MB downloaded (common 434 MB, sg13g2_pr 0.2 MB), 0.8 MB kept. sg13g2_pr has no
              mag/ directory: the sg13g2 fixed devices build their cells with the PDK's cell scripts.

Library GDS sets (openspec/changes/archive/2026-11-24-m5-mask-gds-cif design D19), same pins, installed under their own
PDK root ``<root>/gds/`` (``<root>/gds/ciel/<family>/versions/<pin>/``). Each holds
``<variant>/libs.ref/<lib>/gds/`` of every library that has one for that variant:

``sky130-gds``    sky130A, 10 libraries (2.9 GB downloaded, 211 MB kept, 21 files), one install per library
``gf180mcu-gds``  gf180mcuD, 12 libraries (684 MB downloaded, 130 MB kept, 35 files)
``ihp-gds``       ihp-sg13g2, 4 libraries (456 MB downloaded, 90 MB kept, 33 files)
``sky130-gds-sc``, ``gf180mcu-gds-sc``, ``ihp-gds-sc``: the standard-cell library alone
                  (sky130_fd_sc_hd, gf180mcu_fd_sc_mcu7t5v0, sg13g2_stdcell), for the MASK-RT cases
                  of every CI golden leg. They share the full sets' version directories.

LEF sets (openspec/changes/archive/2026-11-22-m6-lef-def-oasis design D2, tasks 1.2 and 1.4), same pins, installed under their
own PDK root ``<root>/lef/``. Each holds the LEF directories of one standard-cell library:

``sky130-lef``    sky130A/libs.ref/sky130_fd_sc_hd/{lef,techlef}/ (134 MB downloaded, 2.0 MB kept, 8 files)
``gf180mcu-lef``  gf180mcuD/libs.ref/gf180mcu_fd_sc_mcu7t5v0/{lef,techlef}/ (350 MB downloaded, 0.8 MB kept,
                  4 files)
``ihp-lef``       ihp-sg13g2/libs.ref/sg13g2_stdcell/lef/ (441 MB downloaded, 0.2 MB kept, 2 files: the tech
                  LEF sg13g2_tech.lef and sg13g2_stdcell.lef)

xschem data sets (openspec/changes/m8-schematic design D17), same pins, under their own PDK root
``<root>/xschem/``:

``sky130-xschem``    sky130A/libs.tech/xschem (xschem_sky130 2bfd7d65 as installed by open_pdks) and
                     sky130A/libs.tech/netgen (the netgen setup file of SCHEM-LVS-01)
                     20 MB downloaded (common 6.6 MB, sky130_fd_pr 13.9 MB), 6.3 MB kept, 955 files
``gf180mcu-xschem``  gf180mcuD/libs.tech/xschem (gf180mcu_fd_pr 5e4be872 cells/xschem as installed)
                     170 MB downloaded (common), 0.5 MB kept, 269 files
``ihp-xschem``       ihp-sg13g2/libs.tech/xschem and ihp-sg13g2/libs.ref/sg13g2_stdcell/sym/xschem
                     441 MB downloaded (common 434 MB, sg13g2_stdcell 6.4 MB), 3.2 MB kept, 362 files
``ihp-xschem-sc``    ihp-sg13g2/libs.ref/sg13g2_stdcell/sch/xschem, the standard-cell schematics (the
                     sg13g2_inv_1.sch cross-check of the Desktop Beta flow, m9-lvs-simulation task 20.2),
                     under its own PDK root ``<root>/xschem-sc/``: `pdk install` skips a library whose
                     libs.ref/<library> exists, which ihp-xschem's sg13g2_stdcell install creates
                     441 MB downloaded (common 434 MB, sg13g2_stdcell 6.4 MB), 0.5 MB kept, 84 files

netgen and ngspice data sets (openspec/changes/m9-lvs-simulation design D19, task 3.1), same pins, under
their own PDK roots ``<root>/netgen/`` and ``<root>/ngspice/``:

``gf180mcu-netgen``   gf180mcuD/libs.tech/netgen (170 MB downloaded, 2 files kept)
``ihp-netgen``        ihp-sg13g2/libs.tech/netgen (ihp-sg13g2_setup.tcl; 435 MB downloaded, 1 file kept)
``sky130-ngspice``    sky130A/libs.tech/combined, sky130A/libs.tech/ngspice and the
                      sky130A/libs.ref/sky130_fd_pr/spice files they include (20 MB downloaded, 55 MB kept)
``gf180mcu-ngspice``  gf180mcuD/libs.tech/ngspice (170 MB downloaded, 1.6 MB kept)
``ihp-ngspice``       ihp-sg13g2/libs.tech/ngspice and ihp-sg13g2/libs.tech/verilog-a (435 MB downloaded, 1.2 MB kept)

Seal ring reference sets (openspec/changes/m13-tapeout-sealring task 2.1, Q-TAPEOUT-37), under their own PDK
root ``<root>/sealring/``, fetched only when named (docs/contributing/sealring-references.md):

``gf180mcu-sealring``  ciel gf180mcu-792ef670 (the wafer.space template's pin), gf180mcuD/libs.tech/klayout/tech/
                       {scripts,pymacros/sealring_cells,drc} (170 MB downloaded, 17 MB kept, 188 files)
``ihp-sealring``       ihp-sg13g2/libs.tech/klayout/{python,tech/pymacros,tech/scripts,tech/drc}
                       (435 MB downloaded, 105 MB kept, 271 files)

After an install the set's tree digest (SHA-256 over the sorted
"path NUL sha256 LF" records of every file in its subset, paths relative to the
version directory) must equal the set's pinned digest.

``magic-ref`` is a sparse, shallow checkout of Magic at MAGIC_COMMIT into
``build/ref/magic`` with only ``scmos/`` (scmos.tech sources, mos.* display
styles and color maps), ``graphics/`` (the .pt3 fonts and glyph files),
``tcltk/`` (the auxiliary Tcl scripts Magic installs in $CAD_ROOT/magic/tcl) and
``doc/tutcells/`` (Magic's tutorial cells, staged by the ``magic-doc`` golden
inputs of LEG-PL-32..34; openspec/changes/m12-plowing design D14).

Every step is a no-op when its data is present and verified, so CI runs them
behind actions/cache, one cache entry per data set (``--cache-info``).

Usage:
    scripts/fetch_pdk.py [SET ...] [magic-ref] [--cli PATH] [--root DIR]
    scripts/fetch_pdk.py --print-digest [SET]   digest of an installed set (default sky130)
    scripts/fetch_pdk.py --cache-info           GitHub Actions outputs: <set>_key, <set>_path
                                                ("-" in a set name becomes "_": sky130_gds_key)
Default steps: sky130, gf180mcu, ihp and magic-ref; the GDS, LEF, xschem, netgen and ngspice sets only when
named. ``pdk`` is an
alias of ``sky130``.
hefesto-cli comes from --cli, $HEFESTO_CLI, or build/macos-debug/src/cli/hefesto-cli.
The PDK steps need network access (GITHUB_TOKEN, when set, raises the GitHub
API rate limit); the Magic step needs git. Exit status: 0 ok, 1 failure, 2 usage error.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]


@dataclass(frozen=True)
class DataSet:
    """One pinned PDK subset."""

    name: str        # step name and cache-key component
    family: str      # directory under <root>/ciel (Hefesto's family name)
    variant: str     # `pdk install` variant
    version: str     # ciel release hash (the pin)
    libraries: tuple[str, ...]  # the `-lib` libraries installed (`pdk install` needs at least one)
    subset: tuple[str, ...]  # `-only` prefixes, relative to the version directory
    tree_sha256: str
    pdk_dir: str = ""  # the set's PDK root below --root: "" for the tech/.mag sets, "gds" or "lef" for the others
    per_library: bool = False  # one `pdk install` per library, which bounds the peak disk use (m5 D19)

    def pdk_root(self, root: Path) -> Path:
        return root / self.pdk_dir if self.pdk_dir else root

    def version_dir(self, root: Path) -> Path:
        return self.pdk_root(root) / "ciel" / self.family / "versions" / self.version

    def install_commands(self) -> list[str]:
        """The `pdk install` commands: one for every library, or one per library with ``per_library``."""
        only = " ".join(f"-only {sub}/" for sub in self.subset)
        groups = [(lib,) for lib in self.libraries] if self.per_library else [self.libraries]
        return [f"pdk install {self.variant} {self.version} {' '.join(f'-lib {lib}' for lib in group)} "
                f"-accept-license -accept-unverified -unpack-factor 32 {only}" for group in groups]

    def install_script(self) -> str:
        return "; ".join(self.install_commands())

    def cache_key(self) -> str:
        return f"pdk-{self.name}-{self.version[:12]}-{self.tree_sha256[:16]}"

    def output_name(self) -> str:
        """The set's name in GitHub Actions output names (``sky130-gds`` gives ``sky130_gds``)."""
        return self.name.replace("-", "_")


# The spec pin is open_pdks c6df28c1fccb05c286aa0a15e9c4c7dcd8502607 (Q-SCRIPT-9). ciel publishes no
# release for it; its stand-in is the next release, 5740c4a8, three commits later, which changes only
# VERSION and the sub-library reference blocks of sky130.json/gf180mcu.json, so its libs.tech/magic
# files are those of c6df28c1 byte for byte (m4-scripting design D15).
OPEN_PDKS_SPEC_PIN = "c6df28c1fccb05c286aa0a15e9c4c7dcd8502607"
OPEN_PDKS_PIN = "5740c4a81c42f9fe4af5ef2ee258a99151053d28"
IHP_PIN = "5e6d592e4002946a4616f798c357f0f3c06cf3b6"

DATA_SETS = {
    "sky130": DataSet(
        "sky130", "sky130", "sky130A", OPEN_PDKS_PIN, ("sky130_fd_sc_hd", "sky130_fd_pr"),
        ("sky130A/libs.tech/magic", "sky130A/libs.ref/sky130_fd_sc_hd/mag", "sky130A/libs.ref/sky130_fd_pr/mag"),
        "8aedf059155765efbb926f5098dc552834c2de243f094c3d25b4b5d94e4b4b71"),
    "gf180mcu": DataSet(
        "gf180mcu", "gf180mcu", "gf180mcuD", OPEN_PDKS_PIN, ("gf180mcu_fd_sc_mcu7t5v0", "gf180mcu_fd_pr"),
        ("gf180mcuD/libs.tech/magic", "gf180mcuD/libs.ref/gf180mcu_fd_sc_mcu7t5v0/mag",
         "gf180mcuD/libs.ref/gf180mcu_fd_pr/mag"),
        "354c55418060a14c5891c3b5b8af338012097440167d3d69fac0032022919637"),
    "ihp": DataSet(
        "ihp", "ihp-sg13", "ihp-sg13g2", IHP_PIN, ("sg13g2_pr",),
        ("ihp-sg13g2/libs.tech/magic",),
        "e01cd6e2db86f2d0a189f006f93f7f3098a2839f8034013f36037ec7a1d4a1d3"),
}


def gds_set(name: str, tech: DataSet, libraries: tuple[str, ...], digest: str, per_library: bool = False) -> DataSet:
    """A library GDS set (m5-mask-gds-cif design D19): ``libs.ref/<lib>/gds`` of every library, same pin as
    ``tech``, under its own PDK root ``<root>/gds`` so it never shares a version directory with the
    tech/.mag sets (whose `-lib` installs would make `pdk install` skip these libraries as present)."""
    return DataSet(name, tech.family, tech.variant, tech.version, libraries,
                   tuple(f"{tech.variant}/libs.ref/{lib}/gds" for lib in libraries), digest, "gds", per_library)


# Every library with a gds/ directory for the set's variant in the pinned releases (task 1.1 of
# m5-mask-gds-cif). Left out: sky130_ml_xx_hd and gf180mcu_ocd_alpha_{large,misc,small} (.mag only), and
# sky130_fd_pr_reram (sky130B only; `pdk install sky130A` rejects it).
SKY130_GDS_LIBRARIES = (
    "sky130_fd_io", "sky130_fd_pr", "sky130_fd_sc_hd", "sky130_fd_sc_hdll", "sky130_fd_sc_hs", "sky130_fd_sc_hvl",
    "sky130_fd_sc_lp", "sky130_fd_sc_ls", "sky130_fd_sc_ms", "sky130_sram_macros")
GF180MCU_GDS_LIBRARIES = (
    "gf180mcu_as_sc_mcu7t3v3", "gf180mcu_fd_io", "gf180mcu_fd_ip_sram", "gf180mcu_fd_pr", "gf180mcu_fd_sc_mcu7t5v0",
    "gf180mcu_fd_sc_mcu9t5v0", "gf180mcu_ocd_io", "gf180mcu_ocd_ip_sram", "gf180mcu_ocd_sc_rt12t3v3",
    "gf180mcu_osu_sc_gp12t3v3", "gf180mcu_osu_sc_gp9t3v3", "gf180mcu_re_efuse")
IHP_GDS_LIBRARIES = ("sg13g2_io", "sg13g2_pr", "sg13g2_sram", "sg13g2_stdcell")

# sky130 installs one library at a time: its archives total about 3 GB and `pdk install` keeps every archive
# of one command until it ends; its common archive is 6.6 MB, so downloading it per library is cheap. gf180mcu
# and ihp install in one command, downloading their large common archives (170 MB, 434 MB) once.
DATA_SETS.update({
    "sky130-gds": gds_set("sky130-gds", DATA_SETS["sky130"], SKY130_GDS_LIBRARIES,
                          "ff704e64e85d0ee32c28b9ced6ced473c793f873df79b0daf6fda21ee2f87db9", per_library=True),
    "gf180mcu-gds": gds_set("gf180mcu-gds", DATA_SETS["gf180mcu"], GF180MCU_GDS_LIBRARIES,
                            "227560121bb6ce03766f4b2a04224a0c0f233a621b95cabc9bf738eb415348d6"),
    "ihp-gds": gds_set("ihp-gds", DATA_SETS["ihp"], IHP_GDS_LIBRARIES,
                       "cc04c5c56dc037ea18f2f4453f16ec24ad539b1db4f752c332b38f135847eee0"),
    # The standard-cell library of each PDK alone: the MASK-RT cases every CI golden leg replays.
    "sky130-gds-sc": gds_set("sky130-gds-sc", DATA_SETS["sky130"], ("sky130_fd_sc_hd",),
                             "8953c7159e79611b39e7cdf8f9430dafd710d022a72cf34a38640462642c8110"),
    "gf180mcu-gds-sc": gds_set("gf180mcu-gds-sc", DATA_SETS["gf180mcu"], ("gf180mcu_fd_sc_mcu7t5v0",),
                               "50469c4cd42efa29057b2d14c5c60e94228e4c64640233dd32f297c724fdc315"),
    "ihp-gds-sc": gds_set("ihp-gds-sc", DATA_SETS["ihp"], ("sg13g2_stdcell",),
                          "fd0edbc877f78824844fac82eb1172d0c8867cc3494b772e5c30996504559fc2"),
})


def lef_set(name: str, tech: DataSet, library: str, subdirs: tuple[str, ...], digest: str) -> DataSet:
    """A LEF set (m6-lef-def-oasis design D2, task 1.4): the tech LEF and the cell LEF of one standard-cell
    library (``libs.ref/<library>/<subdir>`` for each of ``subdirs``), same pin as ``tech``, under its own PDK
    root ``<root>/lef``: `pdk install` skips a library whose ``libs.ref/<library>`` exists, so a LEF install
    into the tech/.mag or GDS version directories would skip that library there."""
    return DataSet(name, tech.family, tech.variant, tech.version, (library,),
                   tuple(f"{tech.variant}/libs.ref/{library}/{sub}" for sub in subdirs), digest, "lef")


# The tech LEF and the standard-cell LEF of each release (m6 Open Question 6 (a); task 1.2 lists every
# library's lef/ and techlef/). sky130 and gf180mcu ship the tech LEF in techlef/ (one file per corner);
# IHP ships it in lef/ beside the cell LEF.
DATA_SETS.update({
    "sky130-lef": lef_set("sky130-lef", DATA_SETS["sky130"], "sky130_fd_sc_hd", ("lef", "techlef"),
                          "b8ebb4f6dcfe84d1e05c5adb0a9b57efd5c247e4382fc422811f1d7c449bd1c8"),
    "gf180mcu-lef": lef_set("gf180mcu-lef", DATA_SETS["gf180mcu"], "gf180mcu_fd_sc_mcu7t5v0", ("lef", "techlef"),
                            "1b748b5dc37d40a624a59a65b2cce890295d27e73759620161bc03d770a5a95a"),
    "ihp-lef": lef_set("ihp-lef", DATA_SETS["ihp"], "sg13g2_stdcell", ("lef",),
                       "fbc2d9eaf68f4d1c2bc5327f86dd0461b5cbe4123c1a1a227c3db2113a4ed7c8"),
})


def xschem_set(name: str, tech: DataSet, library: str, subset: tuple[str, ...], digest: str) -> DataSet:
    """An xschem data set (openspec/changes/m8-schematic design D17): the xschem trees of the same ciel
    release as ``tech``, under their own PDK root ``<root>/xschem``. ``libs.tech/xschem`` comes from the
    release's common archive; ``library`` is the one `-lib` that `pdk install` needs (the smallest one,
    or the one whose archive holds a subset directory)."""
    return DataSet(name, tech.family, tech.variant, tech.version, (library,), subset, digest, "xschem")


# The xschem trees of the M5 releases (m8-schematic task 2.1, design D17): sky130A holds xschem_sky130
# @ 2bfd7d65, gf180mcuD holds gf180mcu_fd_pr @ 5e4be872 cells/xschem, ihp-sg13g2 holds IHP-Open-PDK
# @ 5e6d592e; libs.ref/sg13g2_stdcell/sym/xschem is in the sg13g2_stdcell archive.
DATA_SETS.update({
    "sky130-xschem": xschem_set("sky130-xschem", DATA_SETS["sky130"], "sky130_fd_pr",
                                ("sky130A/libs.tech/xschem", "sky130A/libs.tech/netgen"),
                                "8a3b28a791383eb5c6f546acb3a6fd42e91ebb954fa986257e7851d2447a78d8"),
    "gf180mcu-xschem": xschem_set("gf180mcu-xschem", DATA_SETS["gf180mcu"], "gf180mcu_fd_pr",
                                  ("gf180mcuD/libs.tech/xschem",), "e70989764fe362e8dc1d59824768c7dbc988eeab11c7ac714a3e6f118e69bad6"),
    "ihp-xschem": xschem_set("ihp-xschem", DATA_SETS["ihp"], "sg13g2_stdcell",
                             ("ihp-sg13g2/libs.tech/xschem", "ihp-sg13g2/libs.ref/sg13g2_stdcell/sym/xschem"),
                             "a38b0850a131fbe4f169b7332541da0012281765419523d7fad255af6a36498b"),
})

# The sg13g2 standard-cell schematics of the same release (m9-lvs-simulation task 20.2, design D19 "Beta flow
# inputs": the PDK's own sg13g2_inv_1.sch is the IHP cross-check netlist). They are in the sg13g2_stdcell archive
# of ciel ihp-sg13g2-5e6d592e; all 84 files equal IHP-Open-PDK @ 5e6d592e's git blobs. Own PDK root, because
# `pdk install` would skip sg13g2_stdcell in ihp-xschem's version directory.
DATA_SETS["ihp-xschem-sc"] = DataSet(
    "ihp-xschem-sc", "ihp-sg13", "ihp-sg13g2", IHP_PIN, ("sg13g2_stdcell",),
    ("ihp-sg13g2/libs.ref/sg13g2_stdcell/sch/xschem",),
    "c11088478aa16779d7e81a006a63b1e5be7aeb8aff55a8267bfabdae2e35bfdd", "xschem-sc")


def tool_set(name: str, tech: DataSet, library: str, subset: tuple[str, ...], digest: str, pdk_dir: str) -> DataSet:
    """A tool data set of openspec/changes/m9-lvs-simulation design D19 (task 3.1): ``libs.tech`` trees of the
    same ciel release as ``tech``, under their own PDK root ``<root>/<pdk_dir>`` (``netgen`` or ``ngspice``).
    The trees come from the release's common archive; ``library`` is the one `-lib` that `pdk install` needs
    (the smallest archive of the variant)."""
    return DataSet(name, tech.family, tech.variant, tech.version, (library,), subset, digest, pdk_dir)


# The netgen setup files and the ngspice model trees of the M5 releases (m9-lvs-simulation design D19,
# task 3.1). sky130's netgen setup file is already in sky130-xschem (the third setup file of Q-LVS-31).
# sky130-ngspice holds the continuous models (libs.tech/combined, Q-SIMADV-2) beside libs.tech/ngspice, and
# libs.ref/sky130_fd_pr/spice, which both trees `.include` (1154 includes; without it no sky130 corner loads).
# ihp-ngspice holds libs.tech/verilog-a, the Verilog-A sources the capture image compiles to OSDI (Q-SIM-23).
DATA_SETS.update({
    "gf180mcu-netgen": tool_set("gf180mcu-netgen", DATA_SETS["gf180mcu"], "gf180mcu_fd_pr",
                                ("gf180mcuD/libs.tech/netgen",),
                                "91b3dffaffe8abcb23b3343fe6089e28e33e5a2416787525e642662d9e26d005", "netgen"),
    "ihp-netgen": tool_set("ihp-netgen", DATA_SETS["ihp"], "sg13g2_pr", ("ihp-sg13g2/libs.tech/netgen",),
                           "7f6cf90b9540018dbde5931a4b922caed6e76e21246b29df31051fd2ce72b080", "netgen"),
    "sky130-ngspice": tool_set("sky130-ngspice", DATA_SETS["sky130"], "sky130_fd_pr",
                               ("sky130A/libs.tech/combined", "sky130A/libs.tech/ngspice",
                                "sky130A/libs.ref/sky130_fd_pr/spice"),
                               "a4e109d0323a049a4f86662a49f9a8b57896c416dfcfd90fb5eb14810a4bb93e", "ngspice"),
    "gf180mcu-ngspice": tool_set("gf180mcu-ngspice", DATA_SETS["gf180mcu"], "gf180mcu_fd_pr",
                                 ("gf180mcuD/libs.tech/ngspice",),
                                 "31ead4717ee917971f1fc5a74381e5b1adcfc664c005d4b69e03268ec84e3783", "ngspice"),
    "ihp-ngspice": tool_set("ihp-ngspice", DATA_SETS["ihp"], "sg13g2_pr",
                            ("ihp-sg13g2/libs.tech/ngspice", "ihp-sg13g2/libs.tech/verilog-a"),
                            "89ad3139194e79c84db1b02bdc5b11ac4920551e8330396b5b5cd678c73dfa0d", "ngspice"),
})

# The seal ring reference sets (openspec/changes/m13-tapeout-sealring task 2.1, Q-TAPEOUT-37; design D2, D7,
# D12), under their own PDK root ``<root>/sealring``, for the KLayout cases TAPEOUT-SEAL-07, -08, -14, -16, -18
# and the CI-only sealring-validate mode (P-18: KLayout runs only in the capture image).
# gf180mcu-sealring is the release wafer.space gf180mcu-project-template d99f6e1b pins (its Makefile's
# PDK_COMMIT, open_pdks 792ef670, VERSION 1.0.616): LibreLane 8494d4fe KLayout.SealRing runs
# libs.tech/klayout/tech/scripts/sealring.py (KLAYOUT_SEALRING_SCRIPT of open_pdks gf180mcu/librelane/config.tcl),
# which loads tech/pymacros/sealring_cells; tech/drc holds gf180mcu.drc and its rule decks.
# ihp-sealring is the IHP 5e6d592e release of the `ihp` set: libs.tech/klayout/python (sg13g2_pycell_lib with the
# `sealring` PCell, pycell4klayout-api, pypreprocessor), tech/pymacros (autorun.lym, which registers SG13_dev),
# tech/scripts (sealring.py, LibreLane's KLAYOUT_SEALRING_SCRIPT for ihp-sg13g2) and tech/drc (ihp-sg13g2.drc
# and its rule decks). Both trees come from the release's common archive; tech/drc keeps its testing/ data
# (`-only` takes directories), 16 MB for gf180mcu and 102 MB for IHP.
GF180MCU_SEALRING_PIN = "792ef67037d74c8c51811eab3ce23cf793491296"
DATA_SETS.update({
    "gf180mcu-sealring": DataSet(
        "gf180mcu-sealring", "gf180mcu", "gf180mcuD", GF180MCU_SEALRING_PIN, ("gf180mcu_fd_pr",),
        ("gf180mcuD/libs.tech/klayout/tech/scripts", "gf180mcuD/libs.tech/klayout/tech/pymacros/sealring_cells",
         "gf180mcuD/libs.tech/klayout/tech/drc"),
        "7c7013277573b7fcb6a09905cda46173821471b5e5adf721bcb5c6de65dbb61a", "sealring"),
    "ihp-sealring": DataSet(
        "ihp-sealring", "ihp-sg13", "ihp-sg13g2", IHP_PIN, ("sg13g2_pr",),
        ("ihp-sg13g2/libs.tech/klayout/python", "ihp-sg13g2/libs.tech/klayout/tech/pymacros",
         "ihp-sg13g2/libs.tech/klayout/tech/scripts", "ihp-sg13g2/libs.tech/klayout/tech/drc"),
        "15a68dbea7f53032bb94276b5818376fe243a4618aa26b84940f1ee8bfc5e3e1", "sealring"),
})
ALIASES = {"pdk": "sky130"}

# The sky130 pins under their M1 names (tools/golden/goldenlib/external.py reads PDK_VERSION).
PDK_VERSION = DATA_SETS["sky130"].version
PDK_SUBSET = DATA_SETS["sky130"].subset
PDK_TREE_SHA256 = DATA_SETS["sky130"].tree_sha256

MAGIC_REPO = "https://github.com/RTimothyEdwards/magic"
MAGIC_COMMIT = "fc5daa9e2856b89a0a3056f296ded1fd4474e39e"
MAGIC_PATHS = ("scmos", "graphics", "tcltk", "doc/tutcells")
MAGIC_DIR = REPO / "build" / "ref" / "magic"


def version_dir(root: Path, name: str = "sky130") -> Path:
    return DATA_SETS[name].version_dir(root)


def tree_digest(base: Path, subset: tuple[str, ...] = PDK_SUBSET) -> str | None:
    """SHA-256 of the subset's files under ``base``, or None when a subset directory is missing."""
    records = []
    for sub in subset:
        top = base / sub
        if not top.is_dir():
            return None
        for path in sorted(p for p in top.rglob("*") if p.is_file()):
            rel = path.relative_to(base).as_posix()
            records.append(rel.encode() + b"\0" + hashlib.sha256(path.read_bytes()).hexdigest().encode() + b"\n")
    return hashlib.sha256(b"".join(sorted(records))).hexdigest()


def set_digest(data: DataSet, root: Path) -> str | None:
    return tree_digest(data.version_dir(root), data.subset)


def default_cli() -> Path:
    env = os.environ.get("HEFESTO_CLI")
    return Path(env) if env else REPO / "build" / "macos-debug" / "src" / "cli" / "hefesto-cli"


def fetch_set(data: DataSet, cli: Path, root: Path) -> bool:
    """Install ``data`` unless it is present and verified; True when it verifies afterwards."""
    tag = f"{data.name}: {data.variant} {data.version[:7]}"
    base = data.version_dir(root)
    if set_digest(data, root) == data.tree_sha256:
        print(f"{tag} subset already present and verified ({base})")
        return True
    if not cli.is_file():
        print(f"{tag}: hefesto-cli not found at {cli} (use --cli or HEFESTO_CLI)", file=sys.stderr)
        return False
    print(f"{tag}: installing into {base}", flush=True)  # before hefesto-cli's own output
    proc = subprocess.run([str(cli), "--no-log", f"--pdk-root={data.pdk_root(root)}", "-c", data.install_script()],
                          check=False)
    if proc.returncode != 0:
        print(f"{tag}: install failed (exit {proc.returncode})", file=sys.stderr)
        return False
    digest = set_digest(data, root)
    if digest != data.tree_sha256:
        print(f"{tag}: tree digest {digest} does not match the pin {data.tree_sha256}", file=sys.stderr)
        return False
    print(f"{tag} subset verified: {base}")
    return True


def git(*args: str, cwd: Path) -> subprocess.CompletedProcess:
    return subprocess.run(["git", *args], cwd=cwd, check=False, capture_output=True, text=True)


def magic_head() -> str | None:
    if not (MAGIC_DIR / ".git").exists():
        return None
    proc = git("rev-parse", "HEAD", cwd=MAGIC_DIR)
    return proc.stdout.strip() if proc.returncode == 0 else None


def magic_ref_key() -> str:
    """The CI cache key of the checkout: the commit and the sparse paths it holds."""
    return f"magic-ref-{MAGIC_COMMIT[:12]}-{'-'.join(path.replace('/', '_') for path in MAGIC_PATHS)}"


def fetch_magic_ref() -> bool:
    if magic_head() == MAGIC_COMMIT and all((MAGIC_DIR / p).is_dir() for p in MAGIC_PATHS):
        print(f"magic-ref: {MAGIC_DIR} already at {MAGIC_COMMIT[:8]}")
        return True
    if MAGIC_DIR.exists() and magic_head() not in (None, MAGIC_COMMIT):
        print(f"magic-ref: {MAGIC_DIR} is a checkout of another commit; move it away first", file=sys.stderr)
        return False
    MAGIC_DIR.mkdir(parents=True, exist_ok=True)
    steps = [("init", "-q"), ("remote", "add", "origin", MAGIC_REPO),
             ("sparse-checkout", "set", *MAGIC_PATHS),
             ("fetch", "-q", "--depth", "1", "--filter=blob:none", "origin", MAGIC_COMMIT),
             ("checkout", "-q", "FETCH_HEAD")]
    if (MAGIC_DIR / ".git").exists():
        steps = steps[2:]  # an interrupted earlier attempt: reuse the repository
    for step in steps:
        proc = git(*step, cwd=MAGIC_DIR)
        if proc.returncode != 0 and step[0] != "remote":
            print(f"magic-ref: git {' '.join(step)} failed: {proc.stderr.strip()}", file=sys.stderr)
            return False
    if magic_head() != MAGIC_COMMIT:
        print(f"magic-ref: HEAD is {magic_head()}, expected {MAGIC_COMMIT}", file=sys.stderr)
        return False
    print(f"magic-ref: sparse checkout of {', '.join(MAGIC_PATHS)} at {MAGIC_COMMIT[:8]} in {MAGIC_DIR}")
    return True


def display_path(path: Path) -> str:
    """``path`` relative to the repository when inside it (actions/cache paths), else absolute."""
    try:
        return path.relative_to(REPO).as_posix()
    except ValueError:
        return path.as_posix()


def cache_info(root: Path) -> list[str]:
    """``<set>_key=`` and ``<set>_path=`` lines for $GITHUB_OUTPUT, one pair per data set and magic-ref."""
    lines = []
    for data in DATA_SETS.values():
        out = data.output_name()
        lines += [f"{out}_key={data.cache_key()}", f"{out}_path={display_path(data.version_dir(root))}"]
    lines += [f"magic_ref_key={magic_ref_key()}", f"magic_ref_path={display_path(MAGIC_DIR)}"]
    return lines


STEPS = (*DATA_SETS, "magic-ref")
# A bare run fetches the tech/.mag sets and magic-ref; the GDS (several GB), LEF and xschem sets only when named.
DEFAULT_STEPS = (*(name for name, data in DATA_SETS.items() if not data.pdk_dir), "magic-ref")


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("steps", nargs="*", choices=(*STEPS, *ALIASES), help="default: sky130 gf180mcu ihp magic-ref")
    parser.add_argument("--cli", type=Path, default=default_cli(), help="hefesto-cli used by the PDK steps")
    parser.add_argument("--root", type=Path, default=REPO / ".cache" / "pdks", help="PDK root")
    parser.add_argument("--print-digest", nargs="?", const="sky130", choices=(*DATA_SETS, *ALIASES),
                        metavar="SET", help="print an installed set's tree digest (default sky130)")
    parser.add_argument("--cache-info", action="store_true", help="print the CI cache keys and paths")
    return parser.parse_args(argv)


def run_steps(steps: list[str], cli: Path, root: Path) -> bool:
    if "magic-ref" in steps and shutil.which("git") is None:
        print("magic-ref: git not found", file=sys.stderr)
        return False
    ok = True
    for step in steps:
        ok = (fetch_magic_ref() if step == "magic-ref" else fetch_set(DATA_SETS[step], cli, root)) and ok
    return ok


def selected_steps(requested: list[str]) -> list[str]:
    """The requested steps in their canonical order, aliases resolved, each once."""
    names = {ALIASES.get(step, step) for step in requested} if requested else set(DEFAULT_STEPS)
    return [step for step in STEPS if step in names]


def main(argv: list[str]) -> int:
    args = parse_args(argv)
    root = args.root.resolve()
    if args.print_digest:
        data = DATA_SETS[ALIASES.get(args.print_digest, args.print_digest)]
        print(set_digest(data, root) or "subset not installed")
        return 0
    if args.cache_info:
        print("\n".join(cache_info(root)))
        return 0
    return 0 if run_steps(selected_steps(args.steps), args.cli.resolve(), root) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

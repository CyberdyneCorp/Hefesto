# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Canonical comparators for golden outputs (design D8; decision X-1).

A comparator is a *canonicalizer*: a ``bytes -> bytes`` function applied to
both the expected (reference) and the actual (Hefesto) output, after the
output's masks. The outputs match when the canonical forms are identical.

``bytes``
    Identity. For records whose order Hefesto reproduces exactly (tile order,
    name-keyed hash order): byte-for-byte after masking.
``ext-cap``
    ``.ext`` files: cap records put in canonical order, everything else byte
    for byte. See ext_cap.py.
``magic-console``
    stdout/stderr of a Magic run: Magic's leading startup preamble removed,
    everything else byte for byte. See magic_console.py.
``drc-console``
    A DRC case's stdout/stderr: ``magic-console``, then ``drc listall why`` texts,
    ``drc list(all) count`` pairs and ``drc count`` lines in canonical order. See
    drc_console.py.
``mag-backup``
    Crash-backup and ``archive write`` files: the ``file`` records put in
    canonical order (Magic: hash order, Hefesto: sorted by name), every byte
    of each record kept. See mag_backup.py.
``polygon-set``
    ``box``/``rect`` lists (``cif see`` feedback saved with ``feedback save``)
    compared as the area each text covers, not as tiles. See polygon_set.py.
``gzip``
    Compressed output (``gds compress``, ``.gds.gz``): both sides are decompressed
    (every gzip member) *before* the masks, then compared byte for byte. The gzip
    header and deflate choices are informative (Q-MASK-223, m5-mask-gds-cif D12).
    Data that is not gzip is compared as ``<not gzip>`` followed by its bytes.
``spice-canonical``
    A SPICE netlist compared electrically, never by bytes (m8-schematic design D10, Q-SCHEM-15, the flat
    netlist of SCHEM-NL-21): both sides are parsed into devices with subcircuits expanded, and they match
    when a bijection of the non-global nodes maps one device set onto the other (same names compared
    case-insensitively, kinds, models and parameter values). A pairwise comparator: the verdict comes
    from ``spice_canonical.compare``, not from equal canonical bytes. See spice_canonical.py.

``oasis-records``
    OASIS files compared as their decoded records (goldenlib/oasis.py ``dump``: one line per
    record with its fields as written, CBLOCK contents decompressed and indented, then the
    validation signature, warnings and any decoding error), so a CBLOCK's compressed bytes are
    compared through its decoded content and sizes (m6-lef-def-oasis design D19). Also a
    display view.
``stream-geometry``
    A GDSII or OASIS stream (either format on either side) compared as flat per-layer merged
    geometry: Manhattan areas in the canonical form of ``polygon-set``, other polygons as a
    canonical polygon list, then texts (m6-lef-def-oasis design D19). See stream_geometry.py.
``stream-hierarchy``
    A GDSII or OASIS stream compared cell by cell without flattening: cell names, each cell's
    own geometry (as ``stream-geometry`` canonicalizes it) and texts, and one line per placed
    instance (AREFs and PLACEMENT repetitions expanded) with its transform and its reference
    properties (PROPATTR/PROPVALUE, ``S_GDS_PROPERTY``) (m6-lef-def-oasis design D19, the OASIS
    write cases). See stream_hierarchy.py.
``stream-elements``
    A GDSII or OASIS stream compared as each cell's element sequence in record order: rectangles,
    polygons from their first vertex, paths, texts and placements (arrays as their sorted
    displacements) with their properties; an OASIS shape repetition shows as such (m6-lef-def-oasis
    design D19, OASIS-052: ``repetitions no`` keeps gds-write's element order). See stream_elements.py.
``spice-cap``
    SPICE netlists of ``ext2spice``: coupling-capacitor lines compared as a multiset (terminals in
    order, index masked), every other line byte for byte (m7-extraction design D21, Q-NETLIST-1).
    ``spice-cap:<node>[,<node>...]`` also treats the named substrate nodes like ground ``0``, so the
    node capacitances to them stay byte for byte. See spice_cap.py.
``sim-cap``
    ``.sim`` files of ``ext2sim``: the same rule for the ``C <n1> <n2> <value>`` coupling lines.
    See sim_cap.py.
``res-ext``
    ``.res.ext`` files of ``extresist``: the resistor records of one net in canonical order, every
    other record byte for byte; record order only, never topology (design D21). See res_ext.py.
``extcheck-console``
    The stdout, stderr and exit status of an external ``extcheck`` run (NL-CHK-01): line endings
    unified, then the ``prog-name`` and ``extcheck-memory`` masks, then byte for byte (m7-extraction
    design D15, D21). See extcheck_console.py.
``lef-text``, ``def-text``
    LEF and DEF files, and the console of LEF/DEF commands: plain text after removing the
    informative progress lines (``Diagnostic:`` lines, ``(This can take a while!)``,
    LefEstimate percentages) and Magic's leading startup preamble (m6-lef-def-oasis design
    D19). See lefdef_text.py.

A *display view* only renders a difference readably; pass or fail is still decided by
the comparator. An output selects one with ``display = "<view>"`` in case.toml:

``gds-records``
    GDSII streams decoded one record per line (goldenlib/gds.py ``dump``), after the
    masks, so the first differing record is named instead of a byte offset.
``oasis-records``
    OASIS files decoded one record per line (goldenlib/oasis.py ``dump``), for outputs
    compared with ``bytes`` (the self-golden byte files of design D19).

To add a format canonicalizer: put it in its own module with its rules in the
module docstring (the spec requires each canonicalizer to be specified next
to its harness), register it in ``COMPARATORS`` and add unit tests.
"""
from __future__ import annotations

import gzip
import zlib
from dataclasses import dataclass
from typing import Callable

from goldenlib.gds import dump as gds_dump
from goldenlib.oasis import dump as oasis_dump

from . import (drc_console, ext_cap, extcheck_console, lefdef_text, mag_backup, magic_console, polygon_set, res_ext, sim_cap,
               spice_canonical, spice_cap, stream_elements, stream_geometry, stream_hierarchy)
from .masks import apply_masks


def gunzip(data: bytes) -> bytes:
    """Every gzip member of ``data`` decompressed; non-gzip data marked, not raised."""
    try:
        return gzip.decompress(data)
    except (OSError, EOFError, zlib.error):
        return b"<not gzip>\n" + data


class _Comparators(dict):
    """The comparator table; a name with an argument (``spice-cap:VSUB``) resolves through the
    module that owns its base name, so ``in`` and lookup accept it."""

    PARAMETRIZED: dict[str, Callable[[str], Callable[[bytes], bytes] | None]] = {
        spice_cap.NAME: spice_cap.parametrized,
    }

    def _resolve(self, name: object) -> Callable[[bytes], bytes] | None:
        if not isinstance(name, str) or ":" not in name:
            return None
        factory = self.PARAMETRIZED.get(name.split(":", 1)[0])
        return factory(name) if factory is not None else None

    def __contains__(self, name: object) -> bool:
        return super().__contains__(name) or self._resolve(name) is not None

    def __missing__(self, name: str) -> Callable[[bytes], bytes]:
        canonical = self._resolve(name)
        if canonical is None:
            raise KeyError(name)
        return canonical


COMPARATORS: dict[str, Callable[[bytes], bytes]] = _Comparators({
    "bytes": lambda data: data,
    "ext-cap": ext_cap.canonicalize,
    "magic-console": magic_console.canonicalize,
    "mag-backup": mag_backup.canonicalize,
    "drc-console": drc_console.canonicalize,
    "polygon-set": polygon_set.canonicalize,
    "gzip": lambda data: data,
    "spice-canonical": spice_canonical.canonical_text,
    "oasis-records": lambda data: oasis_dump(data).encode("utf-8"),
    "stream-geometry": stream_geometry.canonicalize,
    "stream-hierarchy": stream_hierarchy.canonicalize,
    "stream-elements": stream_elements.canonicalize,
    "lef-text": lefdef_text.canonicalize,
    "def-text": lefdef_text.canonicalize,
    "spice-cap": spice_cap.canonicalize,
    "sim-cap": sim_cap.canonicalize,
    "res-ext": res_ext.canonicalize,
    extcheck_console.NAME: extcheck_console.canonicalize,
})

# Comparators whose verdict needs both sides at once (a node bijection); they return the first difference.
PAIRWISE: dict[str, Callable[[bytes, bytes], str | None]] = {
    "spice-canonical": lambda exp, act: spice_canonical.compare(exp.decode("utf-8", errors="replace"),
                                                                act.decode("utf-8", errors="replace")),
}

# Applied before the masks (the masks address fields of the decompressed stream).
DECODERS: dict[str, Callable[[bytes], bytes]] = {"gzip": gunzip}

DISPLAYS: dict[str, Callable[[bytes], bytes]] = {
    "gds-records": lambda data: gds_dump(data).encode("utf-8"),
    "oasis-records": lambda data: oasis_dump(data).encode("utf-8"),
}


def normalized(data: bytes, comparator: str, masks=()) -> bytes:
    """``data`` decoded for ``comparator`` (gzip) and masked: what replay saves per output."""
    return apply_masks(DECODERS.get(comparator, lambda d: d)(data), masks)


@dataclass(frozen=True)
class Result:
    equal: bool
    detail: str = ""


def _first_difference(expected: bytes, actual: bytes) -> str:
    exp_lines, act_lines = expected.split(b"\n"), actual.split(b"\n")
    for number, (exp, act) in enumerate(zip(exp_lines, act_lines), start=1):
        if exp != act:
            return f"line {number}: expected {exp[:120]!r}, got {act[:120]!r}"
    return f"length differs: expected {len(exp_lines)} lines, got {len(act_lines)}"


def compare_bytes(expected: bytes, actual: bytes, comparator: str, masks=(), display: str | None = None) -> Result:
    """Compare two outputs with a named comparator and masks; ``display`` renders a difference."""
    try:
        canonical = COMPARATORS[comparator]
    except KeyError:
        raise ValueError(f"unknown comparator '{comparator}'") from None
    if display is not None and display not in DISPLAYS:
        raise ValueError(f"unknown display view '{display}'")
    exp_masked = normalized(expected, comparator, masks)
    act_masked = normalized(actual, comparator, masks)
    if comparator in PAIRWISE:
        difference = PAIRWISE[comparator](exp_masked, act_masked)
        return Result(True) if difference is None else Result(False, difference)
    exp, act = canonical(exp_masked), canonical(act_masked)
    if exp == act:
        return Result(True)
    if display is not None:
        view = DISPLAYS[display]
        return Result(False, f"{display}: {_first_difference(view(exp_masked), view(act_masked))}")
    return Result(False, _first_difference(exp, act))


def compare_collected(entries, name: str, expected: bytes, actual: bytes) -> str:
    """'' when the collected output ``name`` (``collected/<path>``, goldenlib/collect.py) matches
    under the comparator and masks of the ``[[collect]]`` entry its file name belongs to, else
    the difference."""
    from goldenlib.collect import entry_for

    entry = entry_for(entries, name)
    if entry is None:
        return "no [[collect]] pattern matches it"
    result = compare_bytes(expected, actual, entry.comparator, entry.masks)
    return "" if result.equal else result.detail


# The M9 comparators (m9-lvs-simulation design D19, task 3.4); their rules are in each module's docstring:
# ``lvs-canonical`` (comp.out and comp.json, lvs_canonical.py), ``raw-tolerance`` (ngspice raw files within the
# cross-platform tolerances, pairwise, raw_tolerance.py) and ``meas-table[:<col>=<rel>/<abs>,...]``
# (measurement and statistics tables with per-column tolerances, pairwise, meas_table.py).
from . import lvs_canonical, meas_table, raw_tolerance  # noqa: E402


class _Pairwise(dict):
    """The pairwise table; a name with an argument (``meas-table:tpd=1e-3/0``) resolves through its module."""

    PARAMETRIZED: dict[str, Callable[[str], Callable[[bytes, bytes], str | None] | None]] = {
        meas_table.NAME: meas_table.pairwise,
    }

    def _resolve(self, name: object) -> Callable[[bytes, bytes], str | None] | None:
        if not isinstance(name, str) or ":" not in name:
            return None
        factory = self.PARAMETRIZED.get(name.split(":", 1)[0])
        return factory(name) if factory is not None else None

    def __contains__(self, name: object) -> bool:
        return super().__contains__(name) or self._resolve(name) is not None

    def __missing__(self, name: str) -> Callable[[bytes, bytes], str | None]:
        compare = self._resolve(name)
        if compare is None:
            raise KeyError(name)
        return compare


COMPARATORS[lvs_canonical.NAME] = lvs_canonical.canonicalize
COMPARATORS[raw_tolerance.NAME] = raw_tolerance.canonicalize
COMPARATORS[meas_table.NAME] = meas_table.canonicalize
_Comparators.PARAMETRIZED[meas_table.NAME] = meas_table.parametrized
PAIRWISE = _Pairwise(PAIRWISE)
PAIRWISE[raw_tolerance.NAME] = raw_tolerance.compare
PAIRWISE[meas_table.NAME] = meas_table.pairwise(meas_table.NAME)
# M9 R10 (R10-BETA-2): ``lvs-canonical:value-tolerance=<t>``, pairwise (lvs_canonical.py).
_Comparators.PARAMETRIZED[lvs_canonical.NAME] = lvs_canonical.parametrized
_Pairwise.PARAMETRIZED[lvs_canonical.NAME] = lvs_canonical.pairwise

# The M10 plot comparators (m10-plot-route design D19, task 2.3); their rules are in each module's docstring:
# ``ps-text`` (PostScript byte for byte, the difference named by file section, ps_text.py), ``pnm-image`` (PNM
# exact, the difference as a pixel count, box and first pixel, pnm_image.py), both pairwise, and ``svg-shape``
# (the root element and the numeric width and height of an SVG file, svg_shape.py).
from . import pnm_image, ps_text, svg_shape  # noqa: E402

COMPARATORS[ps_text.NAME] = ps_text.canonicalize
COMPARATORS[pnm_image.NAME] = pnm_image.canonicalize
COMPARATORS[svg_shape.NAME] = svg_shape.canonicalize
PAIRWISE[ps_text.NAME] = ps_text.compare
PAIRWISE[pnm_image.NAME] = pnm_image.compare

# The M13 fill and density comparators (m13-tapeout-fill design D16, task 4.3); their rules are in each module's
# docstring: ``density-text`` (the check_density.py log with its time stamps, Magic's build date and
# ``rlim_cur`` masked: the run's message lines as a multiset, its data lines and the report in order
# (Q-TAPEOUT-78 (a)); the difference named by report section, density_text.py) and ``density-json[:tol=<abs>]`` (hefesto.density/1
# reports: exact, or against a KLayout deck's projection within a tolerance, density_json.py), both pairwise.
from . import density_json, density_text  # noqa: E402

COMPARATORS[density_text.NAME] = density_text.canonicalize
COMPARATORS[density_json.NAME] = density_json.canonicalize
_Comparators.PARAMETRIZED[density_json.NAME] = density_json.parametrized
PAIRWISE[density_text.NAME] = density_text.compare
PAIRWISE[density_json.NAME] = density_json.compare
_Pairwise.PARAMETRIZED[density_json.NAME] = density_json.pairwise
# The M13 sign-off comparators (m13-tapeout-signoff design D12, task 6.2); their rules are in the module docstring:
# ``signoff-results`` (results JSON with the ``timing`` objects removed, offender sets compared as sets) and
# ``signoff-results-subset`` (a hand oracle of oracle.json against a run's results.json), both pairwise.
from . import signoff_results  # noqa: E402

COMPARATORS[signoff_results.NAME] = signoff_results.canonicalize
COMPARATORS[signoff_results.SUBSET] = signoff_results.canonicalize_subset
PAIRWISE[signoff_results.NAME] = signoff_results.compare
PAIRWISE[signoff_results.SUBSET] = signoff_results.compare_subset

# The M13 seal ring checker (openspec/changes/m13-tapeout-sealring task 2.3, design D14): ``ring-closed`` (one
# verdict per layer: closed annulus, open, several components, self-intersecting; overlaps and non-Manhattan
# polygons noted) and ``ring-closed:<L/D>,...`` (restricted to those layers), ring_closed.py. The TAPEOUT-SEAL
# cases use the existing comparators for the rest (stream-geometry, stream-hierarchy, mag-backup, drc-console),
# with the ``gds-dates`` mask on every GDS output (BGNLIB/BGNSTR dates ignored).
from . import ring_closed  # noqa: E402

COMPARATORS[ring_closed.NAME] = ring_closed.canonicalize
_Comparators.PARAMETRIZED[ring_closed.NAME] = ring_closed.parametrized

# The M13 shuttle comparators (m13-tapeout-shuttle design D13, task 5.3); their rules are in package_tree.py's
# docstring: ``package-tree`` (a package listing in MANIFEST.sha256 form, pairwise: missing, extra and changed
# paths) and ``program-verdicts`` (a program precheck's normalised verdicts: check names and verdicts in order).
from . import package_tree  # noqa: E402

COMPARATORS[package_tree.NAME] = package_tree.canonicalize
COMPARATORS[package_tree.VERDICTS_NAME] = package_tree.canonicalize_verdicts
PAIRWISE[package_tree.NAME] = package_tree.compare

# The M10 digital-flow comparator (openspec/changes/m10-digital-flow design D16, task 6.2); its rules are in
# digital_json.py's docstring: ``digital-json[:keys][,tol=<rel>/<abs>]`` (JSON compared by value with member order
# kept and numbers as their source text, pairwise; ``keys`` ignores member order, ``tol=`` is for the live cases).
from . import digital_json  # noqa: E402

COMPARATORS[digital_json.NAME] = digital_json.canonicalize
_Comparators.PARAMETRIZED[digital_json.NAME] = digital_json.parametrized
PAIRWISE[digital_json.NAME] = digital_json.pairwise(digital_json.NAME)
_Pairwise.PARAMETRIZED[digital_json.NAME] = digital_json.pairwise

# The MCP transcript comparator (m11-agent-mcp-server design D16, task 14.1); its rules are in the module
# docstring: ``mcp-transcript`` (a server's standard output against a hefesto.mcp-transcript/1 transcript:
# canonical JSON per line, serverInfo.version, durations and times masked, the order the MCP 2025-06-18 text
# fixes), pairwise.
from . import mcp_transcript  # noqa: E402

COMPARATORS[mcp_transcript.NAME] = mcp_transcript.canonicalize
PAIRWISE[mcp_transcript.NAME] = mcp_transcript.compare

# The M13 seal ring compact oracle (openspec/changes/m13-tapeout-sealring round 3, Q-TAPEOUT-300); its rules are in
# geometry_digest.py's docstring: ``stream-geometry-digest`` (a stream's ``stream-geometry`` text summarised per
# layer: counts, twice the area, SHA-256), for references too large to commit (TAPEOUT-SEAL-08, -16). The capture
# stores the digest itself in expected/ for the comparators of STORED_CANONICAL (capture.py).
from . import geometry_digest  # noqa: E402

COMPARATORS[geometry_digest.NAME] = geometry_digest.canonicalize
STORED_CANONICAL = frozenset({geometry_digest.NAME})

# The M10 reliability comparator (openspec/changes/m10-reliability design D15, task 12.2); its rules are in rel_csv.py's
# docstring: ``rel-csv`` (irdrop-nodes.csv, irdrop-devices.csv, em-items.csv and geometry.csv across platforms: rows
# matched by key, numbers within 1e-9 relative, of the largest drop for drop columns, statuses equal away from their
# thresholds), ``rel-csv:warn=<r>`` (the same with the run's EM warning ratio) and ``rel-csv:exact`` (the same
# platform: byte for byte), pairwise.
from . import rel_csv  # noqa: E402

COMPARATORS[rel_csv.NAME] = rel_csv.canonicalize
_Comparators.PARAMETRIZED[rel_csv.NAME] = rel_csv.parametrized
PAIRWISE[rel_csv.NAME] = rel_csv.compare
_Pairwise.PARAMETRIZED[rel_csv.NAME] = rel_csv.pairwise
# The M10 collaboration comparators (m10-diff-collab design D12, task 10.2):
# ``collab-json`` (diff reports and conflict sidecars, byte-exact) and
# ``collab-xor-area[:<contact>=<r>+<r>,...]`` (the union area of a report's
# added and removed paint per type against Magic's `xor` cell), both pairwise.
from . import collab_json  # noqa: E402

PAIRWISE[collab_json.NAME] = collab_json.compare_exact
_Pairwise.PARAMETRIZED[collab_json.AREA_NAME] = collab_json.pairwise

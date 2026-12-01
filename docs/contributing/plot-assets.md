# Plot assets copied from Magic

The PostScript writer (`src/core/src/plot/ps/`, capability plot-output
"PostScript file layout" and "Platform mechanism of plot output") embeds
Magic's PostScript prologue at configure time, so every platform writes it
byte for byte without a Magic installation (m10-plot-route design D8).

| File | Source | SHA-256 |
|---|---|---|
| `assets/plot/magicps.pro` | Magic 8.3.694 `magic/magicps.pro` at fc5daa9e, unmodified | `fff0911bd8f60188036ff1ba19051ced9ba188e1278b1e035d49787fe00372e8` |

The unit test `Prologue embedded` (`tests/unit/plot/ps/postscript_test.cpp`)
checks the embedded bytes against this digest, against the file in
`assets/plot/` and against the prologue in the MISC-PLOT-01 capture. When
Magic's pin moves, copy the new file unmodified, update the digest here and
in the test, and recapture MISC-PLOT-01 in CI (`golden-capture.yml`).

The PNM colour files in `assets/plot/` (`mos.7bit.*`) are described with
the technology `plot` section reader (`src/core/src/plot/tech/sources.cmake`).

## Validating plot files (`plot-validate`)

The optional `plot-validate` mode of `.github/workflows/golden-capture.yml`
(m10-plot-route task 2.8, design D2) renders the plot files with two CI-only
tools: Ghostscript (`gs -q -dSAFER -dNOPAUSE -dBATCH -sDEVICE=ppmraw`) on
every captured `.ps` in `tests/golden/MISC/cases/MISC-PLOT-*/expected/` and
on every `.ps` hefesto-cli writes when it replays those cases, and resvg on
every `.svg` hefesto-cli writes. A PostScript error, a non-zero exit status
or an SVG parse or render error fails the job; an empty captured file
(MISC-PLOT-11, where Magic crashed, Q-MISC-103) is skipped. A Magic capture
that is invalid PostScript under an approved decision is listed in
`EXPECTED_PS_ERRORS` of `tools/golden/plot_validate.py` (today MISC-PLOT-03's
`c.ps`, whose label `lab(1` Magic writes unescaped, Q-MISC-42): it passes only
while Ghostscript still reports an error for it, and Hefesto's replayed file
of the same case must render. Both tools are
pinned with exact versions, SHA-256 digests and licences in
`tools/golden/pins.toml`: `[ci_tools.ghostscript]` (AGPL-3.0-or-later, built
from the release source in the job) and `[ci_tools.resvg]` (Apache-2.0 OR
MIT, the release binary). Hefesto never links, ships or runs them.

Run it with `gh workflow run golden-capture.yml --ref <branch> -f
mode=plot-validate` (optionally `-f cases="tests/golden/MISC/cases/MISC-PLOT-01
..."`); the verdicts are in the job summary and the `plot-validate` artifact.
Locally, with `gs` and `resvg` on `PATH`: `python3 tools/golden/replay.py
--hefesto-cli <cli> --output-dir out/replayed <cases>`, then `python3
tools/golden/plot_validate.py --ps tests/golden/MISC/cases/MISC-PLOT-01/expected
--ps out/replayed --svg out/replayed --out out` (`--gs` and `--resvg` name
other executables).

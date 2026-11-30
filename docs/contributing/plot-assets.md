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

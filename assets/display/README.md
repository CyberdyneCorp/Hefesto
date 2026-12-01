# Bundled display style set

The `7bit` display-style and colour-map files of Magic 8.3.694 (commit
`fc5daa9e2856b89a0a3056f296ded1fd4474e39e`, directory `scmos/`), copied
unmodified (decision Q-MISC-44; capability plot-output "Platform mechanism
of plot output" and "SVG plot"). They are what Magic's null display
(`-dnull`) loads for the `mos` style type. The build embeds them in the core
(`src/core/src/display/export/sources.cmake`), so no Magic installation is
needed on any platform, iPadOS included.

| File | Used for |
|---|---|
| `mos.7bit.dstyle`, `mos.7bit.std.cmap` | the last fallback of the `7bit` display style set (`display::bundled_7bit_style_set`): the `default` and `draw <type>` colours of a `style pnm` block, and the styles `plot svg` draws with in a session that loaded no display styles, when no `mos.7bit.*` file is found on the search path |

Their notices are Magic's (UC Berkeley) and, in the header of
`mos.7bit.dstyle`, the MOSIS / University of Southern California notice;
both are reproduced in `THIRD_PARTY_NOTICES.md`. Do not edit these files:
replace them only with the files of the pinned Magic commit.

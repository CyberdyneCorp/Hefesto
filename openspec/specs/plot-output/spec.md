# Plot Output

## Purpose

Defines hard-copy/plot output of layout: the `plot` command and its subcommands (`postscript`, `pnm`, `svg`, `parameters` and `help`; Magic's `versatec`, `gremlin` and `pixels` are described for reference only, since Hefesto drops the Versatec and HP RTL devices as a platform deviation, Q-MISC-51 (a)), the plot parameters, the technology-file `plot` section with its per-device styles, and the exact content of the generated PostScript (encapsulated PostScript using the Magic prologue) and PNM (binary P6) files. Printer spooling and obsolete raster devices are documented informatively.

Related capabilities (referenced, not duplicated): `tech-file-format` (section syntax, type-list syntax), `display-style-files` (display style table, colour map and `.dstyle` files), `cmd-paint-erase` (layer-list arguments including `labels`/`subcell`, unique-prefix keyword matching), `ui-windows-and-views` (layout window, box tool, expansion state), `layout-geometry-model` (tile planes, canonical tile decomposition and hierarchical enumeration order), `tech-file-format` Requirement "Router technology section grammar" (the `layer1`/`layer2` widths used for label offsets).

## Requirements

### Requirement: Plot command and plotted region

The system SHALL provide `plot <option> ...` where `<option>` is matched by unique prefix against `postscript`, `pnm`, `svg`, `parameters` and `help` (informative: Magic 8.3.694's default build also offers `versatec`, and adds `svg` only when built with Cairo and the Tcl wrapper; `gremlin` and `pixels` are compiled out. Hefesto deviates as a platform decision, in both `magic-compat` settings: it offers `svg` with every display and does not offer `versatec`, see Q-MISC-51); no option prints the help list ("The "plot" commands are:" followed by one line per option); an unknown option reports ""<x>" isn't a valid plot option." and prints the help. For every output option the plotted window is the layout window under the pointer or the only layout window ("The cursor must be over a layout window to plot." otherwise); the plotted area is the box if the box lies in that window's root cell, else the root cell's bounding box; the default layer set is the window's visible layers, plus labels when the window displays labels, plus subcell outlines; an explicit layer-list argument replaces that set (special names `labels` and `subcell` select labels and unexpanded-subcell outlines). Hierarchy is plotted according to the window's expansion state: paint and labels of expanded cells, bounding boxes of unexpanded subcells.

Compatibility: behavioral

```ebnf
plot_cmd   = "plot" , [ ws , ( ps_cmd | pnm_cmd | svg_cmd | param_cmd | "help" ) ] ;
ps_cmd     = "postscript" , ws , file , [ ws , layers ] ;
pnm_cmd    = "pnm" , ws , file , [ ws , width_px , [ ws , layers ] ] ;
svg_cmd    = "svg" , ws , file ;
param_cmd  = "parameters" , [ ws , name , ws , value ] ;
```

(Magic ref: plot/plotCmd.c:89-361, commands/CmdSubrs.c:485-640) (See Q-MISC-51.)

#### Scenario: Box outside the root cell
- **GIVEN** a layout window showing cell TOP whose bounding box is (0,0)-(200,100), and the box tool in a different window's cell
- **WHEN** the user runs `plot postscript out.ps`
- **THEN** the area (0,0)-(200,100) of TOP is plotted

#### Scenario: Invalid option
- **WHEN** the user runs `plot foo`
- **THEN** ""foo" isn't a valid plot option." is reported followed by the option list

#### Scenario: No raster printer device (Hefesto deviates)
- **WHEN** the user runs `plot versatec`, with `magic-compat` ON or OFF
- **THEN** ""versatec" isn't a valid plot option." is reported followed by the option list `postscript`, `pnm`, `svg`, `parameters`, `help` (Magic rasterises the area and spools it to a printer; Q-MISC-51)

### Requirement: Plot parameters

`plot parameters` SHALL print all parameters, and `plot parameters <name> <value>` SHALL set one, with `<name>` matched by unique prefix against the table below, letters compared without case (Magic's `Lookup`, whose table is lower case, so `PS_Width` sets `ps_width` and `ps_cellid` is ambiguous); an unknown name reports ""<name>" isn't a valid plot parameter." and prints all parameters; a value violating the constraint reports the message shown and leaves the parameter unchanged.

Compatibility: behavioral

| Name | Default | Constraint / meaning |
|---|---|---|
| `showcellnames` | true | `true`/`false` (prefix); draw cell name and instance id inside unexpanded-cell outlines |
| `ps_cellidfont` | `/Helvetica` | PostScript font name for instance ids |
| `ps_namefont` | `/HelveticaBold` | font for cell names |
| `ps_labelfont` | `/Helvetica` | font for labels |
| `ps_cellidsize` | 8 | integer > 0, points |
| `ps_namesize` | 12 | integer > 0, points |
| `ps_labelsize` | 12 | integer > 0, points |
| `ps_boundary` | true | draw outlines around each style's material |
| `ps_width` | 612 | integer > 0, page width in points (8.5 in) |
| `ps_height` | 792 | integer > 0, page height in points (11 in) |
| `ps_margin` | 72 | integer ≥ 0, points |
| `pnmmaxmem` | 65536 | integer 1..4194304, KB of raster memory ("pnmmaxmem must be an integer greater than zero." below 1, as Magic; "pnmmaxmem must be an integer 1-4194304." above 4194304, Q-MISC-49) |
| `pnmdownsample` | 0 | integer ≥ 0, base-2 log of the downsampling factor |
| `pnmbackground` | 255 | integer 0..255, background grey level |

The printed listing (informative) groups parameters under "General plotting parameters are:", "Postscript plotting parameters are:" and "PNM plotting parameters are:", e.g. `    PS_width:       612 (8.500 in)`.

Hefesto deviates (Q-MISC-51, platform, both `magic-compat` settings): Magic's default build also has `cellidfont`, `cellnamefont`, `labelfont`, `directory`, `dotsperinch`, `printer`, `spoolcommand`, `swathheight`, `width` and `plottype`, listed under "HP/Versatec plotting parameters are:", and `pnmplotRTL`, listed as the last line of the PNM group. Hefesto neither lists nor accepts them; in Hefesto these names are unknown parameters. The golden cases that print the listing (MISC-PLOT-05, MISC-PLOT-17) carry these lines as a documented deviation.

(Magic ref: plot/plotMain.c:280-650, plot/plotPS.c:123-135, plot/plotPNM.c:77-82, plot/plotVers.c:108-142) (See Q-MISC-49, Q-MISC-51.)

#### Scenario: Reject zero label size
- **WHEN** the user runs `plot parameters ps_labelsize 0`
- **THEN** "PS_labelSize must be an integer greater than zero." is reported and the size stays 12

#### Scenario: Ambiguous parameter prefix
- **WHEN** the user runs `plot parameters ps_cellid 3`
- **THEN** ""ps_cellid" isn't a valid plot parameter." is reported and all parameters are printed (`ps_cellidfont` and `ps_cellidsize` both match)

#### Scenario: pnmmaxmem limit
- **WHEN** the user runs `plot parameters pnmmaxmem 0`, then `plot parameters pnmmaxmem 4194305`, with `magic-compat` ON or OFF
- **THEN** "pnmmaxmem must be an integer greater than zero." (Magic's text) and then "pnmmaxmem must be an integer 1-4194304." are reported and `pnmmaxmem` stays 65536 (Q-MISC-49)

#### Scenario: Plot type sets resolution
- **WHEN** the user runs `plot parameters plottype hpgl2`, with `magic-compat` ON or OFF
- **THEN** ""plottype" isn't a valid plot parameter." is reported and all parameters are printed (Magic sets dotsperinch to 300 and width to 10650; Q-MISC-51)

### Requirement: Technology plot section structure

The technology `plot` section SHALL consist of `style <name>` lines, where `<name>` is exactly one of `postscript`, `pnm`, `gremlin`, `versatec`, `colorversatec`, `pixels`, each followed by lines interpreted by that style's grammar. A `style` line with other than two fields reports ""style" lines must have exactly two arguments"; an unknown style name reports "Plot style "<name>" doesn't exist.  Ignoring." and the following lines up to the next `style` are skipped; a non-style line before any `style` reports "Must declare a plot style before anything else." and lines are skipped until the next `style`. The section is optional; when absent, PNM plotting uses the display-derived defaults (with the warning "Warning:  No plot section in techfile, using defaults." at plot time) and PostScript output contains no paint styles. Styles of all kinds are reset at every technology load.

Compatibility: exact

```ebnf
plot_section = "plot" , nl , { style_block } , "end" , nl ;
style_block  = "style" , ws , style_name , nl , { style_line , nl } ;
style_name   = "postscript" | "pnm" | "gremlin" | "versatec" | "colorversatec" | "pixels" ;
```

(Magic ref: plot/plotMain.c:55-260)

#### Scenario: Unknown style skipped
- **GIVEN** a plot section `style laser` followed by `m1 1 S` and then `style postscript` with `m1 1 S`
- **WHEN** the technology is loaded
- **THEN** one error is reported for `laser`, and only the postscript style receives the m1 line

### Requirement: PostScript style lines

Within `style postscript` each line SHALL have 9, 5 or 3 fields ("\"ps\" lines must have either 9, 5, or 3 arguments." otherwise):

- 9 fields — stipple pattern: `<index> <row0> … <row7>`, index a decimal integer, each row parsed as up to 8 hexadecimal digits (32 bits).
- 5 fields — colour: `<index> <c> <m> <y> <k>`, decimal integers each reduced modulo 256 (low 8 bits), CMYK.
- 3 fields — layer style: `<types> <color-index> <fill>`, where `<color-index>` must be an integer ("2nd field must be an integer") and `<fill>` is `S` (solid), `X` (outline with cross), `B` (outline only) or an integer pattern index ("3rd field must be an integer or "S", "X", or "B"."). The type list is expanded so that naming a type also covers the types in its layer-composition set, then restricted to user-visible types.

Patterns, colours and layer styles are each kept in reverse order of appearance (the last line comes first) and are emitted in that order.

Compatibility: exact

```ebnf
ps_line     = ps_pattern | ps_color | ps_layer ;
ps_pattern  = integer , 8 * ( ws , hex8 ) ;
ps_color    = integer , 4 * ( ws , integer ) ;
ps_layer    = types , ws , integer , ws , ( "S" | "X" | "B" | integer ) ;
hex8        = hexdigit , { hexdigit } ;   (* at most 8 significant digits *)
```

Example:

```
style postscript
 5 C3C3C3C3 3C3C3C3C C3C3C3C3 3C3C3C3C C3C3C3C3 3C3C3C3C C3C3C3C3 3C3C3C3C
 10 0 0 0 255
 12 200 0 50 0
 poly 12 5
 m1 10 S
 pc,m1c 10 X
```

(Magic ref: plot/plotPS.c:175-323)

#### Scenario: Reverse order of styles
- **GIVEN** the example above
- **WHEN** a PostScript plot is produced
- **THEN** the colour definitions appear as `/col12 ...` then `/col10 ...`, and the layer styles are processed in the order `pc,m1c`, `m1`, `poly`

### Requirement: PostScript file layout

`plot postscript <file>` SHALL write `<file>` (opened relative to the current directory, error "Couldn't write PS file "<file>"." on failure) with the following content, where (x0,y0)-(x1,y1) is the plotted area, X = x1−x0, Y = y1−y0, W, H, M are `ps_width`, `ps_height`, `ps_margin`, and all floats are single precision:

1. Scale: s = min((W − 2M)/X, (H − 2M)/Y). If labels are plotted, the label margin values n_x, n_y, p_x, p_y (requirement "PostScript label margins") are computed and s = min((W − 2M − n_x − p_x)/X, (H − 2M − n_y − p_y)/Y); otherwise all margins are 0. Then tw = trunc(X·s) + n_x + p_x and th = trunc(Y·s) + n_y + p_y.
2. Header lines: `%!PS-Adobe-3.0 EPSF-3.0`; `%%BoundingBox: M M tw+M th+M`; `%%DocumentNeededResources: font <idfont>` followed by ` font <namefont>` unless it equals the id font and ` font <labelfont>` unless it equals either; `%%EndComments`.
3. The prologue file `magicps.pro` copied verbatim (searched in the current directory then the system library directory); if missing, the line `postscript_prolog_is_missing` surrounded by blank lines.
4. Font procedures `/f1 { %.3f <labelfont> sf } def`, `/f2 { %.3f <namefont> sf } def`, `/f3 { %.3f <idfont> sf } def` with sizes labelsize/s, namesize/s, idsize/s.
5. For each colour: `/col<i> {%.3f %.3f %.3f %.3f sc} bind def` with each component /255.0.
6. For each pattern: `{<` then each row printed twice as `%08lx%08lx` (lowercase hex), then `>} <i> dp`.
7. `%%EndResource`, `%%EndProlog`, blank line, `%%Page: 1 1`, `/pgsave save def bop`, `% 0 0 offsets`, `ninit`, `<M+n_x> <M+n_y> translate`, `%.3f %.3f scale` (s, s), `minit`, `0 0 X Y gsave rectclip`, `l2`, `sp`, blank line.
8. Paint (requirement "PostScript paint output"), then unexpanded-subcell outlines if selected (requirement "PostScript cell outlines"), then, if labels are selected, label outlines followed by `grestore` and `f1 0 setgray` and the label texts (requirement "PostScript labels"); without labels just `grestore`.
9. Trailer: `pgsave restore showpage`, blank line, `%%Trailer`, `MAGICsave restore`, `%%EOF`.

All coordinates written in the page body are integers relative to (x0, y0) in internal units; the line width state starts at "medium".

Compatibility: exact

(Magic ref: plot/plotPS.c:1126-1334, magic/magicps.pro:1-72)

#### Scenario: Header of a 10 x 10 plot
- **GIVEN** default parameters, no labels selected, and a plotted area (0,0)-(10,10)
- **WHEN** a PostScript plot is produced
- **THEN** s = min(468/10, 648/10) = 46.8, the second line is `%%BoundingBox: 72 72 540 540`, the third is `%%DocumentNeededResources: font /Helvetica font /HelveticaBold`
- **AND** the font lines are `/f1 { 0.256 /Helvetica sf } def`, `/f2 { 0.256 /HelveticaBold sf } def`, `/f3 { 0.171 /Helvetica sf } def`, and the page setup contains `72 72 translate`, `46.800 46.800 scale` and `0 0 10 10 gsave rectclip`

### Requirement: PostScript paint output

For each PostScript layer style in order, the system SHALL write `col<color-index>`, then `<pattern> sl` if the fill is a pattern index, then process every tile of the style's types (intersected with the selected layers) in the hierarchical tile enumeration order (cell's own planes in plane order, each plane's tiles in canonical enumeration order, then subcells recursively), transformed to root coordinates, as follows; at the end of the style the pending rectangle and pending line are flushed and both buffers reset.

- Fill `X` or `B`: if the line width is not medium write `l2`; then if the tile's x-offset x = xbot − x0 ≥ 0, xbot ≤ x1, y-offset y ≥ 0 and ybot ≤ y1, write `x y w h mx` (X) or `x y w h mr` (B) with unclipped width and height; nothing else is done for the tile.
- Diagonal (split) tile: flush the pending rectangle and line and reset buffers; clip the triangle to the area and write its n vertices `x y ` each followed by `n tb`; if boundaries are on, write `l1` if the width is not thin, and draw the first non-axis-parallel polygon edge as `xa ya xb yb ml`.
- Other tile: clip to the area to get (x, y, w, h) relative to (x0, y0). Merge into the pending rectangle if it has the same width and x and is vertically adjacent (above: height grows; below: y moves down and height grows), else if it has the same height and y and is horizontally adjacent; otherwise flush the pending rectangle and make this one pending. Then if boundaries are on and the width is not thin, write `l1`.
- Flushing a pending rectangle of positive width writes `x y w h ms` for fill `S`, else `x y x+w y+h fb`.
- If boundaries are on, for each side (bottom, left, top, right — skipping sides a split tile does not have and sides at the plane's infinite boundary) every neighbouring segment whose type is not in the current style's selected types yields a boundary segment clipped to the tile side, transformed to root coordinates, and passed to the line buffer. Neighbours are visited left-to-right along the bottom, bottom-to-top along the left, right-to-left along the top and top-to-bottom along the right.
- Line buffer: a segment is normalised so x1 ≤ x2 (then so y1 ≤ y2 by swapping endpoints) relative to (x0, y0); it is dropped if it lies entirely left of 0 or right of X, or entirely below 0 or above Y (no partial clipping). A vertical segment with the same x as a pending vertical segment that touches it end-to-end extends it; likewise horizontal; otherwise the pending line is flushed and this one becomes pending. Flushing writes `dx x y hl` for horizontal (dx > 0), `dy x y vl` for vertical, `x1 y1 x2 y2 ml` otherwise; a zero-length pending line writes nothing.

Line width changes are written only when the width changes (`l1` thin, `l2` medium, `l3` thick).

Compatibility: exact

(Magic ref: plot/plotPS.c:336-747, plot/plotPS.c:1277-1293)

#### Scenario: Single solid square with boundary (verify against Magic)
- **GIVEN** a postscript style `m1 10 S`, boundaries on, and one metal1 tile (0,0)-(10,10) surrounded by space, plotted with area (0,0)-(10,10)
- **WHEN** the paint section is written
- **THEN** the lines after `sp` and a blank line are, in order: `col10`, `l1`, `10 0 0 hl`, `10 0 0 vl`, `10 0 10 hl`, `0 0 10 10 ms`, `10 10 0 vl`

#### Scenario: Box partially left of the area is dropped
- **GIVEN** an `X` style and a contact tile (−2,0)-(4,4) with plotted area (0,0)-(10,10)
- **WHEN** the paint section is written
- **THEN** no `mx` command is written for that tile (see Q-MISC-41)

### Requirement: PostScript cell outlines

When subcell outlines are selected, for every unexpanded subcell instance (each array element separately, not the root) in hierarchical order the system SHALL write `l3` if the width is not thick, its bounding box transformed to root coordinates as `x y w h mr` (subject to the same left/bottom drop rule), and, if `showcellnames` is true, `f2 (<cell name>) 5 cx ny lb` with cx = (xtop + xbot − 2·x0)/2 and ny = (2·ytop + ybot − 3·y0)/3, and `f3 (<instance id>) 5 cx iy lb` with iy = (ytop + 2·ybot − 3·y0)/3 (integer division truncating toward zero), each only when the point lies within [0, X] × [0, Y]. The instance id is the use id followed by `[x]`, `[y]` or `[y,x]` array indices, prefixed by `*` for a locked instance. Afterwards pending rectangle and line are flushed.

Compatibility: exact

(Magic ref: plot/plotPS.c:1050-1105, plot/plotPS.c:1295-1302, database/DBcellbox.c:62-107)

#### Scenario: Cell outline text
- **GIVEN** an unexpanded instance `inv_0` of cell `inv` whose root bounding box is (0,0)-(30,60) and plotted area (0,0)-(100,100)
- **WHEN** outlines are written
- **THEN** the output contains `0 0 30 60 mr`, `f2 (inv) 5 15 40 lb` and `f3 (inv_0) 5 15 20 lb`

### Requirement: PostScript labels

When labels are selected, the system SHALL (a) for each label in hierarchical order write `l2` if needed and a marker: point label `d x y pl` (cross of half-size d), line label via the line buffer, area label `x y w h mr`; then flush; (b) write `grestore` and `f1 0 setgray`; (c) for each label write `(<text>) <p> <x> <y> lb` when −d ≤ x ≤ X + d and −d ≤ y ≤ Y + d. The offset d = max(metal width, poly width)/8 from the router technology (integer division, at least 1; default widths 2 give d = 1). The anchor (x, y) and code p depend on the label's justification J after transformation: y = top + d (J ∈ {N, NE, NW}), centre-y (J ∈ {CENTER, W, E}, integer mean), bottom − d (J ∈ {S, SE, SW}); x = left − d (J ∈ {W, NW, SW}), centre-x (J ∈ {CENTER, N, S}), right + d (J ∈ {E, NE, SE}); p = 5 CENTER, 1 N, 0 NE, 4 E, 12 SE, 13 S, 15 SW, 7 W, 3 NW. In label texts, cell names and instance ids, each `(`, `)` and `\` SHALL be written preceded by a `\`, in both `magic-compat` settings, so the file is valid PostScript (Magic writes them unescaped, which produces an invalid file; see Q-MISC-42). Rendered-font attributes of labels are ignored. Label margins (requirement "PostScript label margins") count the characters of the unescaped text.

Compatibility: exact

(Magic ref: plot/plotPS.c:761-1030, plot/plotPS.c:1170-1177, plot/plotPS.c:1304-1324, dbwind/DBWdisplay.c:121-122) (See Q-MISC-42.)

#### Scenario: North-justified point label
- **GIVEN** d = 1, plotted area origin (0,0), and a point label "vdd" at (5,5) with justification N
- **WHEN** labels are written
- **THEN** the marker line is `1 5 5 pl` and the text line is `(vdd) 1 5 6 lb`

#### Scenario: Parenthesis in a label
- **GIVEN** d = 1, plotted area origin (0,0), and a point label "a(1)" at (5,5) with justification N
- **WHEN** labels are written, with `magic-compat` ON or OFF
- **THEN** the text line is `(a\(1\)) 1 5 6 lb`

### Requirement: PostScript label margins

Before computing the final scale the system SHALL estimate label overhang in points: with s0 the scale computed without labels, d' = trunc(d / s0), for each label with anchor (x, y) and code p (requirement "PostScript labels"): urx = trunc((x − x1)/s0), ury = trunc((y − y1)/s0), llx = trunc((x0 − x)/s0), lly = trunc((y0 − y)/s0) (x, y are relative to the area origin while x0, x1, y0, y1 are absolute; see Q-MISC-43); text width tw = len(text) × trunc(labelsize × 0.7), text height th = trunc(labelsize × 1.4); then adjust by p: 0: ury += th + d', urx += tw + d'; 4: ury += th/2, lly += th/2, urx += tw + d'; 12: lly += th + d', urx += tw + d'; 13: lly += th + d', urx += tw/2, llx += tw/2; 15: lly += th + d', llx += tw + d'; 7: ury += th/2, lly += th/2, llx += tw + d'; 3: ury += th + d', llx += tw + d'; 1: ury += th + d', urx += tw/2, llx += tw/2; 5: all four += half sizes. The margins are p_x = max(0, urx), p_y = max(0, ury), n_x = max(0, llx), n_y = max(0, lly) over all labels.

Compatibility: exact

(Magic ref: plot/plotPS.c:857-929, plot/plotPS.c:1179-1195)

#### Scenario: No labels gives zero margins
- **GIVEN** a plot with the labels layer not selected
- **WHEN** the scale is computed
- **THEN** all four margins are 0 and the translate line is `M M translate`

### Requirement: PNM style lines

Within `style pnm`, lines SHALL be recognised by the prefix of their first field (case-sensitive): `color [file]` loads a colour map (default `<display-style-type>.7bit.mraster.cmap`), `dstyle [file]` loads a display-style file (default `<display-style-type>.7bit.mraster_dstyle`), `default` assigns every user type the blend of the colours of all display styles that draw it, `draw <type>` does the same for one type, `draw <type> <style>` replaces the type's colour with the named style's colour (from the loaded dstyle file if any, else from the display style table; unknown style: "Unknown drawing style "<s>" for PNM plot." and the type keeps its previous colour), `map <type> <type>…` blends the colours of the listed types into the first type's colour; unknown first words are ignored. Colour-map files contain up to 128 lines `r g b` (lines starting with `#` and blank lines skipped); dstyle files contain a `display_styles` section of lines `ord mask color outline fill stipple shortname longname` whose colour index refers to the loaded colour map when in range, else to the display colour table; a format error reports "Format error in ..." and disables PNM plotting ("PNM module initialization had failed; cannot plot"). If no type received a colour by the end of the section, `default` is applied. A type is drawn only if one of its contributing styles has a nonzero write mask.

Colour blending of a new colour P over an existing colour C, per channel: v = P − 127 + floor(C / 2), clamped below at 0. The initial colour of every type is white (255,255,255), so the first blend yields P.

Compatibility: exact

```ebnf
pnm_line = ( "color" , [ ws , file ] ) | ( "dstyle" , [ ws , file ] ) | "default"
         | ( "draw" , ws , type , [ ws , style_name ] ) | ( "map" , ws , type , { ws , type } ) ;
```

(Magic ref: plot/plotPNM.c:1087-1279, plot/plotPNM.c:1300-1507, plot/plotPNM.c:1013-1067)

#### Scenario: Blending two display styles
- **GIVEN** a type drawn by two display styles with colours (0,0,255) then (255,0,0)
- **WHEN** `draw <type>` is processed
- **THEN** after the first style the colour is (0,0,255) and after the second it is (255−127+0, 0−127+0 → 0, 0−127+127) = (128, 0, 0)

### Requirement: PNM rasterisation and file format

`plot pnm <file> [width [layers]]` SHALL produce a binary PPM image as follows (width default 1000 pixels; a non-integer width reports "Width should be an integer number of pixels"; width ≤ 0 reports "PNM module given negative pixel width; cannot plot"):

1. B = bounding box of all tiles of the plotted layers clipped to the plotted area, searched in every expanded cell over every plane from the DRC check plane on (DRC check, DRC error and router-hint planes, then the technology's planes), as Magic's DBTreeSrTiles does; a pending DRC check area (an edit's area grown by the DRC halo, kept while `drc off`) therefore enlarges B though it is never drawn. With magic-compat OFF the DRC check plane is left out of B (Q-MISC-137). If there is none, print "Empty region, no plot" and write nothing. Labels and cell outlines are not drawn in PNM output.
2. scale = 1 / (1 / (Bw / width)) (single precision); scale_over_2 = ceil(scale/2) if scale > 2 or 1/scale is not an integer, else 0. Image size im_x = trunc(Bw / scale), im_y = trunc(Bh / scale).
3. The raster covers B grown by scale_over_2 on each side at one sample per internal unit (divided by 2^k when downsampling k is in effect; k is increased automatically, with the message "<2^k>X downsampling forced by memory size requirements." and two explanatory lines, while pnmmaxmem×1024 < (3·scale + 2·scale_over_2)·3·raster_width / 4^k). The raster is processed in horizontal strips from top to bottom when it does not fit in memory; each strip is cleared to the background grey and every paint tile (contacts once, on their home plane; DRC error and router-hint tiles too) whose type has a nonzero write mask is blended into it with its type colour, pixel by pixel; diagonal tiles fill the pixels whose position satisfies the triangle inequality of the split.
4. Output pixel (i, j) (j = 0 at the top) samples raster position (x, y) = (scale_over_2 + scale·i, scale_over_2 + scale·(rows − 1 − j)) truncated to integers. Without antialiasing (scale_over_2 = 0) the raster value at (x, y) is copied. With antialiasing the value is Σ_dx Σ_dy w(dx)·w(dy)·R(x+dx, y+dy) / N over dx, dy ∈ [−h, h), h = scale_over_2 / 2^k, skipping rows beyond the raster top, where w(o) = L(min(1023, trunc(|o| / (scale / 2^(k+1)) × 1024))) with L(i) = sinc(i/1024)·sinc(i/2048) (L(0) = 1, π = 3.14159265), N = Σ over the full window of w(dx)·w(dy); each channel is truncated to 0..255.
5. File: name gets `.pnm` appended if it contains no `.`; content `P6\n<im_x> <im_y>\n255\n` followed by im_y rows of im_x RGB byte triples, top row first. The message "PNM image dimensions: <im_x> x <im_y>" is printed.

Compatibility: exact with magic-compat ON; with it OFF the DRC check plane does not enter B (Q-MISC-137)

(Magic ref: plot/plotPNM.c:147-293, plot/plotPNM.c:314-535, plot/plotPNM.c:555-996, plot/plotCmd.c:290-338, database/DBcellsrch.c:236-281, drc/DRCcontin.c:259-272)

#### Scenario: One pixel per unit
- **GIVEN** metal1 tiles (0,0)-(10,10) and (90,90)-(100,100), metal1 PNM colour C, background 255, and `plot pnm out 100 m1`
- **WHEN** the plot is written
- **THEN** the file `out.pnm` starts with `P6\n100 100\n255\n`, the first (top-left) pixel is (255,255,255), the last pixel of the first row is C, and the first pixel of the last row is C

#### Scenario: Antialiasing triggered by fractional scale
- **GIVEN** a 100-unit-wide plotted region and width 50
- **WHEN** the plot is computed
- **THEN** scale = 2.0, 1/scale = 0.5 is not an integer, so scale_over_2 = 1 and the image is 50 pixels wide with antialiasing

#### Scenario: Image size over a pending DRC check area
- **GIVEN** a technology whose DRC halo is 20, `drc off`, an expanded subcell with metal1 over (0,0)-(100,10) placed by `getcell` (which leaves `checkpaint` over (-20,-20)-(120,30) in the parent), the box (-50,-50)-(150,60) and `plot pnm halo 100` (Q-MISC-136, MISC-PLOT-21)
- **WHEN** the plot is written with magic-compat ON
- **THEN** B is (-20,-20)-(120,30), scale = 1.4 and the file starts with `P6\n100 35\n255\n`; the check area is drawn as background
- **AND** with magic-compat OFF B is the metal1 bar and the file starts with `P6\n100 10\n255\n` (Q-MISC-137)

### Requirement: SVG plot

`plot svg <file>` SHALL write an SVG document (SVG 1.1; Magic's Cairo surface writes SVG 1.2) of the current layout window's visible contents (window frame decorations and the box cursor excluded) at the window's pixel size, appending `.svg` when the name has no extension (the extension test follows requirement "Plot behaviour with magic-compat off" for `magic-compat` OFF). Hefesto SHALL provide `plot svg` with every display and in headless sessions, where the window has its headless frame (512 × 484 pixels, Magic's null-display screen). The document is produced by the view export of capability `hefesto-rendering` (requirement "View export to SVG and PNG"): its root element has `width` and `height` equal to the window's screen area in pixels and a `viewBox` of the same size, and it contains the layers, labels and cell outlines the window draws. Hefesto deviates with `magic-compat` ON as well (platform decision, Q-MISC-52): Magic writes SVG only when it is built with Cairo and the Tcl wrapper and runs with the Cairo display; with another display it reports `Must be running in mode "-d XR" (CAIRO) to get SVG output.` and writes nothing, and without Cairo `svg` is not a plot option. The file is written through the plot's atomic file (requirement "Plot behaviour with magic-compat off" and Q-MISC-53 apply as to the other plot formats): a failed export (`DISPLAY-EXPORT-*`) or write error leaves no file and an existing file of that name unchanged. Informative: the drawing inside Magic's file is Cairo's rendering of the display, with `width` and `height` written in points (`512pt` for a 512-pixel window); only the file name, the numeric width and height and well-formedness are compared with Magic (see Q-MISC-52).

Compatibility: behavioral

(Magic ref: graphics/grTCairo1.c:354-404, plot/plotCmd.c:270-287) (See Q-MISC-52, Q-MISC-53, Q-MISC-55, Q-MISC-113, Q-MISC-120.)

#### Scenario: Extension appended
- **WHEN** the user runs `plot svg view`
- **THEN** the file `view.svg` is written with the window's width and height

#### Scenario: Headless SVG
- **GIVEN** a headless session with one layout window in its default frame
- **WHEN** the user runs `plot svg v`
- **THEN** `v.svg` is an SVG document whose root element has a positive `width` and `height` equal to the window's screen area in pixels

#### Scenario: SVG with magic-compat ON in a headless session
- **GIVEN** a headless session with `magic-compat` ON and one layout window whose screen area `windowpositions` reports as `x0 y0 x1 y1` (in its default 512 × 484 frame with the border, caption and scroll bars: `11 11 507 479`)
- **WHEN** the user runs `plot svg v`
- **THEN** `v.svg` is written with `width` x1 − x0 + 1 and `height` y1 − y0 + 1 (`497` and `469`), where Magic without the Cairo display writes nothing (Q-MISC-52 ON-mode deviation)

#### Scenario: SVG extension with a dot in the directory
- **WHEN** the user runs `plot svg dir.v2/out`
- **THEN** with `magic-compat` ON the file `dir.v2/out` is written (the whole path has a dot), and with it OFF the file `dir.v2/out.svg`

#### Scenario: Failed SVG export leaves no file
- **GIVEN** an existing file `v.svg`
- **WHEN** `plot svg v` fails (for example the document would pass the element limit, `DISPLAY-EXPORT-002`)
- **THEN** `v.svg` is unchanged and no temporary file is left in its directory

#### Scenario: SVG without display styles
- **GIVEN** a session with no display styles loaded (a headless session whose display class found no style files)
- **WHEN** the user runs `plot svg v`
- **THEN** the technology's styletype is read for Magic's null display (`<styletype>.7bit.dstyle` and its color map, from `.` and the system library path, as `plot pnm` reads them) and the window is drawn with it; when those files are not found either, the bundled `mos.7bit.dstyle` and `mos.7bit.std.cmap` are used for the `mos` style type, as `plot pnm` uses them (proposed Q-MISC-120), and for another style type `DISPLAY-EXPORT-004` is reported and no file is written

#### Scenario: SVG with no display style files at all
- **GIVEN** a session with no display styles loaded, a technology of style type `mos`, and no `mos.7bit.*` file in `.`, the technology's directory or the library path (the iPadOS app, or a headless session without a Magic installation)
- **WHEN** the user runs `plot svg v`, with `magic-compat` ON or OFF
- **THEN** `v.svg` is written with the window drawn in the styles of the bundled `mos.7bit.dstyle` and `mos.7bit.std.cmap`, the same document as a session that loaded those two files as its display styles (proposed Q-MISC-120)

#### Scenario: SVG file that cannot be created
- **WHEN** the user runs `plot svg missing/v` and the directory `missing` does not exist
- **THEN** with `magic-compat` ON nothing is written and nothing is reported (Magic's Cairo surface fails silently; Q-MISC-113, resolution: compat), and with it OFF `PLOT-CMD-004` reports `Couldn't write SVG file "missing/v".`

### Requirement: Raster printer and legacy plot devices

The `versatec`, `colorversatec`, `gremlin` and `pixels` styles of the technology `plot` section SHALL be accepted for technology-file compatibility and ignored: no error is reported for their lines, whatever they contain, and no output uses them. Hefesto SHALL NOT provide `plot versatec`, `plot gremlin`, `plot pixels`, PNM output to HP RTL/HPGL2 plotters or printer spooling (see Q-MISC-51, Q-MISC-44). For `gremlin` and `pixels` this is what Magic's default build does (both devices are compiled out). For Versatec and HP RTL Hefesto deviates, as a platform decision in both `magic-compat` settings: Magic's default build parses the `versatec` and `colorversatec` lines (reporting malformed ones), provides `plot versatec` and spools raster plots. Informative: Magic's style-line grammar is: `versatec`: `<types> X|B` or `<types>` followed by 16 hexadecimal stipple words ("\"versatec\" lines must have either 2 or 17 fields."); `colorversatec`: `<types> X|B` or `<types> <color> w1 … wn` with color one of `black cyan magenta yellow K C M Y` and n ∈ {1, 2, 4, 8, 16} words repeated to 16; `gremlin`: `<types> X|B|<integer>`; `pixels`: lines ignored; raster plots are written to a temporary file in the `directory` parameter and printed by running the `spoolcommand` with the printer and file names.

Compatibility: behavioral

(Magic ref: plot/plotInt.h:28, plot/plotVers.c:212-498, plot/plotVers.c:1063-1493, plot/plotGremln.c:131-217, plot/plotPixels.c:149-181, plot/plotPNM.c:745-815, plot/plotPNM.c:895-954) (See Q-MISC-44, Q-MISC-45, Q-MISC-51.)

#### Scenario: Versatec lines accepted
- **GIVEN** a `style versatec` block with `m1 X` and a line `m2 1 2 3`
- **WHEN** the technology is loaded
- **THEN** no error is reported and no plot uses the lines (Magic reports ""versatec" lines must have either 2 or 17 fields." for the second line; Q-MISC-51)

### Requirement: Platform mechanism of plot output

Magic locates `magicps.pro` and display-style and colour-map files on its system library path and spools raster plots through an external command in a temporary directory (see Q-MISC-44). Hefesto SHALL embed the PostScript prologue text of Magic 8.3.694 byte-for-byte; a PostScript plot SHALL always contain the embedded prologue, and a `magicps.pro` file on disk is not read. The PNM colours come from two sources, as in Magic:
- **`default` and `draw <type>`** blend the colours of the display styles that draw each type. Magic takes them from the display style table and colour map its display loaded (`GrStyleTable`), so a Magic session with a graphics display can give other PNM colours than a headless one. Hefesto computes them when the technology is loaded, from the `7bit` display class of the technology's style type, the class Magic's null display uses (`mos.7bit.dstyle` and `mos.7bit.std.cmap` for the `mos` style type), whatever display the session has (Q-MISC-57, resolution: (a)): the two files are searched in the current directory, then in the technology file's directory, then among Hefesto's bundled resources. Magic's null display (`-dnull`) has no bit planes, so every display style it loads has write mask 0 and a headless Magic paints none of these types: its PNM image is the background only, the size of the paint box (every PNM golden capture). Hefesto follows Q-MISC-108 (resolution: compat): in a headless session (no display styles, as Magic's `-dnull`) with `magic-compat` ON, the write masks these types take from display styles are 0 and only masks from a `dstyle` file (`draw <type> <style>` after `dstyle`, and `map` of such types) paint, so the image is Magic's background-only one; with `magic-compat` OFF, and in a session with a display, the `7bit` write masks paint the blended colours.
- **`color` and `dstyle` lines** load a plot-only colour map and style table (default names `<style type>.7bit.mraster.cmap` and `<style type>.7bit.mraster_dstyle`), used by `draw <type> <style>` and discarded at the end of the section. They SHALL search the current directory, then the technology file's directory, then the bundled resources. Magic searches the current directory, then its system library path (`SysLibPath`), which Hefesto does not have; the technology's directory takes its place. A `color` or `dstyle` file larger than 1 MiB is a format error (`Format error in colormap file`, `Format error in display style file`) and is not read past that size, in both `magic-compat` settings (Q-MISC-56); Magic reads any size, but uses at most 128 colours and one line per display style.

Hefesto SHALL bundle, unmodified and with Magic's notice, `mos.7bit.mraster.cmap` and `mos.7bit.mraster_dstyle` (for `color` and `dstyle` lines without a file name) and `mos.7bit.dstyle` and `mos.7bit.std.cmap` (for the `default` colours, and the styles `plot svg` draws with, when no display style set is loaded or found). The last two are display assets (`assets/display/`, the bundled `7bit` display style set of the `mos` style type); a `color` or `dstyle` line that names one of them finds it as the plot's own bundled files. Hefesto SHALL NOT start a process to print a plot on any platform.

Compatibility: informative

(Magic ref: plot/plotPS.c:1221-1232, graphics/grDStyle.c:243, plot/plotPNM.c:386-388, plot/plotPNM.c:1033-1060, plot/plotPNM.c:1150-1165, plot/plotPNM.c:1261-1279, plot/plotPNM.c:1305-1318, plot/plotPNM.c:1360-1400, plot/plotPNM.c:1456-1507, dbwind/DBWdisplay.c:1750-1765, graphics/grMain.c:215-216, plot/plotVers.c:1474-1483) (See Q-MISC-44, Q-MISC-56.)

#### Scenario: Prologue embedded
- **GIVEN** no `magicps.pro` file on disk
- **WHEN** Hefesto writes a PostScript plot
- **THEN** the output contains the standard prologue rather than `postscript_prolog_is_missing`

#### Scenario: Oversized colour map file
- **GIVEN** a `style pnm` with `color big.cmap`, where `big.cmap` is a 2 MiB file of comment lines
- **WHEN** the technology is loaded, with `magic-compat` ON or OFF
- **THEN** `Format error in colormap file` is reported, PNM plotting is disabled for the technology, and no more than 1 MiB and one byte of the file is read

#### Scenario: Default PNM colours on an iPad
- **GIVEN** the sky130A technology, whose `style pnm` has `default` and no `color` or `dstyle` line, in the iPadOS app (a session with a display) with no Magic installation
- **WHEN** the user runs `plot pnm inv 200`
- **THEN** the image is written with the blended colours of the display styles in the bundled `mos.7bit.dstyle` and `mos.7bit.std.cmap`; the `mos.7bit.mraster` files are not used

#### Scenario: Headless PNM plot from display styles with magic-compat on
- **GIVEN** a headless session (no display styles) with `magic-compat` ON and a technology whose `style pnm` has only `default`
- **WHEN** the user runs `plot pnm out 100` over painted metal1
- **THEN** `out.pnm` has the size of the paint box and only the background colour, as Magic's null display writes it (Q-MISC-108)

#### Scenario: Headless PNM plot from display styles with magic-compat off
- **GIVEN** the same session and technology with `magic-compat` OFF
- **WHEN** the user runs `plot pnm out 100` over painted metal1
- **THEN** metal1's pixels have the blended `7bit` colour of its display styles

#### Scenario: Headless PNM plot from a dstyle file with magic-compat on
- **GIVEN** a headless session with `magic-compat` ON and a `style pnm` with `dstyle my.dstyle` and `draw metal1 first`
- **WHEN** the user runs `plot pnm out 100` over painted metal1
- **THEN** metal1 is painted with the file style's colour: masks from a `dstyle` file are not display masks

### Requirement: Plot behaviour with magic-compat off

With `magic-compat` OFF, plotting SHALL differ from Magic in exactly these points; with it ON, each is as the other requirements of this capability state:
- **Rectangles that start outside the area (Q-MISC-41).** An `X` or `B` style tile and an unexpanded-cell outline are written when any part of them overlaps the plotted area, not only when the lower-left corner lies inside it. PostScript's clipping (`rectclip`) trims them.
- **Label margins (Q-MISC-43).** The label overhang of requirement "PostScript label margins" uses urx = trunc((x − X)/s0), ury = trunc((y − Y)/s0), llx = trunc(−x/s0) and lly = trunc(−y/s0), where X and Y are the area's width and height: every bound is relative to the area origin, as the anchor (x, y) is, so the margins do not depend on where the area lies.
- **File extension (Q-MISC-55).** `plot pnm` and `plot svg` append their extension when the file name after the last `/` has no `.`, instead of testing the whole path.

Compatibility: native

(Hefesto decision: docs/decisions/cross-cutting.md#X-2) (See Q-MISC-41, Q-MISC-43, Q-MISC-55.)

#### Scenario: Cell outline across the left edge with magic-compat off
- **GIVEN** `magic-compat` OFF, an unexpanded instance whose root bounding box is (−10,0)-(20,30), and a plotted area (0,0)-(100,100)
- **WHEN** a PostScript plot with subcell outlines is written
- **THEN** the output contains `-10 0 30 30 mr`

#### Scenario: Cell outline across the left edge with magic-compat on
- **GIVEN** `magic-compat` ON, an unexpanded instance whose root bounding box is (−10,0)-(20,30), and a plotted area (0,0)-(100,100)
- **WHEN** a PostScript plot with subcell outlines is written
- **THEN** no `mr` line is written for that outline, as Magic

#### Scenario: Margins away from the origin with magic-compat off
- **GIVEN** `magic-compat` OFF and the same labels plotted once with the area (0,0)-(100,100) and once with the area (1000,1000)-(1100,1100) shifted with them
- **WHEN** both plots are written
- **THEN** both files have the same `%%BoundingBox` and scale

#### Scenario: Margins away from the origin with magic-compat on
- **GIVEN** `magic-compat` ON and a point label at the centre of the area (1000,1000)-(1100,1100)
- **WHEN** a PostScript plot with labels is written
- **THEN** the left and bottom margins are computed as Magic does, llx = trunc((1000 − 50)/s0) and lly = trunc((1000 − 50)/s0) from the absolute area corner and the relative anchor (50, 50), so the `%%BoundingBox` and scale differ from those of the same plot with the area at (0,0)-(100,100)

#### Scenario: Dot in a directory name with magic-compat off
- **GIVEN** `magic-compat` OFF
- **WHEN** the user runs `plot pnm dir.v2/out 100`
- **THEN** the file `dir.v2/out.pnm` is written

#### Scenario: Dot in a directory name with magic-compat on
- **GIVEN** `magic-compat` ON
- **WHEN** the user runs `plot pnm dir.v2/out 100`
- **THEN** the file `dir.v2/out` is written, with no extension, as Magic

### Requirement: Plot output safety and limits

In both `magic-compat` settings plotting SHALL NOT crash, hang or write a partial file:
- **Zero-area PostScript plot (Q-MISC-48).** When the plotted area has zero width or height, `plot postscript` reports "Nothing to plot: the plotted area has zero width or height." and writes no file.
- **PNM memory arithmetic (Q-MISC-49).** Memory sizes are computed in 64-bit integers; every strip advances by at least one output row; the forced downsampling stops at a factor of 2^15, and an image that still does not fit in `pnmmaxmem` is reported and not written. The image is at most 65 535 pixels on each side; a larger width is reported and nothing is written.
- **Malformed style lines (Q-MISC-50).** A `map` line with no type and a `style postscript` line with a non-integer index, colour component or colour field are reported at technology load and ignored. A layer style naming an undefined colour or pattern is reported once per plot and skipped.
- **Complete files (Q-MISC-53).** Each output is written to a temporary file in the target directory, created exclusively, synced to storage and renamed onto the target name only when complete (a file system that does not support the sync is not an error; any other sync error, such as a full disk or quota, fails the plot); a target that is a symbolic link is written through the link, as Magic's `fopen` does. An interrupted plot prints Magic's interrupt message, and a failed write reports the error; in both cases the temporary file is removed and an existing file of the target name is unchanged.
- **No `plot` section.** A PostScript plot in a technology without a `plot` section writes the header, the prologue and the page with no paint styles, using the default fonts (Magic exits with a segmentation fault there, MISC-PLOT-11).
- **Cross-platform identity (Q-MISC-54).** PostScript and PNM output for the same inputs are byte-identical on Linux x86_64, Linux aarch64 and macOS arm64; the PNM antialiasing kernel is a fixed table, not computed from the platform's math library.

Compatibility: native

(Hefesto decisions: docs/decisions/cross-cutting.md#X-1, docs/decisions/cross-cutting.md#X-2) (See Q-MISC-48, Q-MISC-49, Q-MISC-50, Q-MISC-53, Q-MISC-54.)

#### Scenario: Zero-width box
- **GIVEN** the box (10,0)-(10,50) in the root cell of the plotted window
- **WHEN** the user runs `plot postscript z.ps`
- **THEN** "Nothing to plot: the plotted area has zero width or height." is reported and `z.ps` is not created

#### Scenario: Undefined colour in a PostScript style
- **GIVEN** a `style postscript` layer line `m1 99 S` and no colour 99
- **WHEN** the user runs `plot postscript u.ps`, with `magic-compat` ON or OFF
- **THEN** the undefined colour is reported once, `u.ps` is written without `col99` and the other styles are plotted

#### Scenario: PostScript plot without a plot section
- **GIVEN** a technology with no `plot` section
- **WHEN** the user runs `plot postscript x.ps`, with `magic-compat` ON or OFF
- **THEN** `x.ps` is written with `%%DocumentNeededResources: font /Helvetica font /HelveticaBold`, no paint styles and the trailer, and the session continues

#### Scenario: Strip smaller than the antialiasing halo
- **GIVEN** `plot parameters pnmmaxmem 1` and a region whose scale gives scale_over_2 = 40
- **WHEN** the user runs `plot pnm big 2000`
- **THEN** the plot finishes, or reports that it does not fit and writes nothing, within the plot benchmark's time limit; it never loops without progress

#### Scenario: Downsampling cap
- **GIVEN** `plot parameters pnmdownsample 16`, or a region that would need more than 2^15 downsampling to fit in `pnmmaxmem`
- **WHEN** the user runs `plot pnm out`, with `magic-compat` ON or OFF
- **THEN** `PLOT-PNM-002` is reported and no file is written

#### Scenario: Interrupted PNM plot keeps the old file
- **GIVEN** a file `out.pnm` from an earlier plot
- **WHEN** a new `plot pnm out 4000` is interrupted
- **THEN** " *** interrupted ***" is printed and `out.pnm` is byte-identical to the earlier file, with no temporary file left in the directory

#### Scenario: Sync failure keeps the old file
- **GIVEN** a file `out.ps` from an earlier plot
- **WHEN** a new `plot postscript out.ps` is written but syncing it to storage fails with a full disk or quota error
- **THEN** the plot fails with the error, `out.ps` is unchanged and no temporary file is left; a file system that does not support the sync is not an error

#### Scenario: Bare map line
- **GIVEN** a `style pnm` block containing the line `map`
- **WHEN** the technology is loaded
- **THEN** the line is reported and ignored, and the technology loads

### Requirement: Plot export from the desktop

The desktop app SHALL offer File > "Export Image…", which plots the current layout window as PostScript, PNM, SVG or PNG. For PostScript and PNM the dialog SHALL offer the plotted area (box or whole cell, as requirement "Plot command and plotted region" chooses) and the layers (the window's visible layers by default), and for PNM the width. SVG and PNG export what the window shows, as `plot svg` does, so for them the dialog offers no area or layer choice; PNG offers the image size. The dialog SHALL run the same command as the console (`plot postscript`, `plot pnm`, `plot svg`; PNG through the view export of capability `hefesto-rendering`), so the console shows the command and its messages. The plot runs with the progress and cancel controls of long operations. On iPadOS the same action is in the document menu, and the file goes to the share sheet.

Compatibility: native

(Hefesto decisions: docs/decisions/product.md#P-13, docs/decisions/audit/DECISIONS.md#D-37)

#### Scenario: Export as PostScript
- **GIVEN** a layout window with a box in its root cell
- **WHEN** the user chooses File > "Export Image…", picks PostScript and the file `chip.ps`
- **THEN** the console shows `plot postscript chip.ps` and the file is the same as the command writes

#### Scenario: Export the whole cell with a box in it
- **GIVEN** a layout window whose root cell holds the box, and the dialog's area set to Cell
- **WHEN** the user exports as PostScript
- **THEN** the console shows `pushbox`, `box values` with the cell's bounding box, the `plot postscript` line and `popbox`; the file is the plot of the whole cell and the box is as it was before

#### Scenario: Export size limits in the dialog
- **GIVEN** the Export Image dialog
- **WHEN** the PNM width is outside 1 to 65 535 pixels, or a PNG side is outside 1 to 16 384 pixels
- **THEN** the dialog shows the PLOT-PNM-003 or DISPLAY-EXPORT-001 error and Export is disabled

#### Scenario: PNG export says what it leaves out
- **GIVEN** the Export Image dialog with PNG chosen
- **WHEN** it is shown
- **THEN** the size defaults to the window's pixel size, the area and layers are disabled with the reason, and an ◆ note says that bitmap-font label text and cell names are not drawn (Q-MISC-111 (a)); the console shows a `#` comment line for the export

#### Scenario: Stop during a long export
- **GIVEN** the dialog exporting the whole cell as PNM at 4000 pixels, with a box in the root cell
- **WHEN** the user presses Stop on the dialog's running card while `plot pnm` runs
- **THEN** the click is taken during the plot (the desktop draws frames while the export's commands run and report), the plot ends at its next check of the interrupt token, `popbox` still restores the box, the dialog and the console show `▲ [Interrupted]`, and console lines typed meanwhile wait until the export ended; Stop pressed between two of the export's lines sets no token and skips the lines not yet run except `popbox`

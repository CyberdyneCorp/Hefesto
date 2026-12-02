# Hefesto Rendering

## Purpose
Defines Hefesto's GPU rendering for the 2D layout view. One internal rendering interface sits over two backends. On the desktop (Linux and macOS) the backend is Vulkan, through MoltenVK on macOS; the canvas is a Raven viewport. On iPadOS the backend is Metal. The look of the layout comes from Magic display style files, so PDK colors and stipples appear as they do in Magic. The 3D view uses the same interface (see capability `hefesto-3d-visualization`).

## Requirements

### Requirement: Rendering abstraction with Metal and Vulkan backends
All drawing SHALL go through one internal, API-neutral rendering interface. The interface SHALL provide:
- buffers and textures
- pipelines for filled, stippled, outlined, text and line primitives
- render passes
- frame presentation

The backends SHALL be:
- **Desktop:** Vulkan 1.2 or later; on macOS through MoltenVK. It SHALL draw inside a Raven viewport, either through a draw callback within Raven's render pass or into a texture that the viewport presents.
- **iPadOS:** Metal.

There SHALL be no OpenGL backend. Code outside the backend modules SHALL NOT call Metal or Vulkan directly.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-3, docs/decisions/product.md#P-11)

#### Scenario: Backend selection
- **WHEN** the desktop app starts on Linux or macOS
- **THEN** the Vulkan backend SHALL draw the canvas in a Raven viewport, and the iPadOS app SHALL draw the same view code through the Metal backend

### Requirement: Style-file-faithful 2D drawing
The 2D layout view SHALL draw every layer with the fill, stipple, outline, color and pale variant given by the display style files and the tech `styles` section. These are specified by capabilities `display-style-files` and `tech-styles-section`. The view SHALL also draw the following as specified by capability `ui-windows-and-views`:
- labels
- port markers
- subcell outlines and names
- grid
- box
- selection
- feedback
- DRC error styles

The default style variant SHALL be Magic's OpenGL dstyle/cmap variant, which uses true color with translucency. Other variants SHALL be selectable in settings. Stipple bit orientation SHALL follow Magic's OpenGL/Cairo driver.

Compatibility: behavioral

(Hefesto decision: docs/decisions/cross-cutting.md#X-5)

#### Scenario: PDK colors
- **GIVEN** the sky130A tech and its display styles
- **WHEN** a layout is displayed
- **THEN** each layer SHALL use the color and stipple pattern that Magic would use for that style

### Requirement: Large-layout performance
The 2D view SHALL keep interactive pan and zoom on large layouts, using level-of-detail culling, cached tessellation and incremental GPU buffer updates after edits. The targets are given in capability `hefesto-performance`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-3)

#### Scenario: Incremental redraw after paint
- **WHEN** a single rectangle is painted
- **THEN** only GPU data for the affected region SHALL be updated, not the whole layout

### Requirement: High-DPI and color management
Rendering SHALL respect the display scale factor on every platform (Retina, HiDPI). It SHALL map the colors in style files as sRGB.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-3)

#### Scenario: Retina display
- **WHEN** Hefesto runs on a 2× display
- **THEN** outlines and text SHALL be drawn at native pixel resolution, not upscaled

### Requirement: View export to SVG and PNG
Hefesto SHALL export the contents of a layout view as an SVG 1.1 document or a PNG image, on every platform and in headless sessions, without a GPU and without Cairo. The export SHALL draw what the 2D view draws for the same window state (requirement "Style-file-faithful 2D drawing"): layers with their fills, stipples and outlines in display-style order, labels, unexpanded-cell outlines with their names, and the grid and box only when asked. The export SHALL be computed from the same scene model the renderer draws, so the view and its export do not drift apart.

Both formats map root coordinates to pixels with the window's view mapping (requirement "View mapping" of `ui-windows-and-views`; without one, the scene's bounds framed as a newly loaded cell). A filled rectangle covers the pixels from its mapped lower-left corner up to, but not including, its mapped upper-right corner, as Magic's OpenGL fill does; lines (outlines, label rectangles, port lines, cell boxes, the diagonals of a `cross` style, which are skipped under 4 pixels) are 1-pixel runs in the style's 8-bit line pattern; stipples are anchored to the window's bottom-left pixel (row 0 of the pattern on the bottom row, the most significant bit leftmost); translucent fills use Magic's OpenGL colour compensation (Q-UI-35) and alpha = mask/127. Font labels are drawn from their glyph outlines (nonzero fill) when their text is at least 5 pixels high; bitmap label text uses Magic's four label sizes (10, 14, 18, 24 pixels) placed by justification 5 pixels from the label rectangle.

- **SVG.** The root element has `version="1.1"`, `width` and `height` equal to the exported pixel size and a `viewBox` of the same size. Each stipple used is one `<pattern>` (one `<rect>` per run of set bits), applied through a `<mask>`; each scene layer is one `<g>` holding its fill as a `<path>` of merged rectangles and triangles and its lines as `<path>`s of the same 1-pixel runs the PNG draws, in display-style order; each label is a `<g>` with its rectangle and port lines and its text as an SVG `text` element (font family `Helvetica, Arial, sans-serif`); a font label's `text` is written at its text height on the lower-left corner of its unrotated text box (justified and offset from the centre of the label rectangle), with its font's name first in the font family when the name is a plain identifier (letters, digits, `_` and `-`, starting with a letter), and, when the label is rotated, with `transform="rotate(-r x y)"`: `r` the label's rotation in integer degrees in [0, 360) and (`x`, `y`) the pixel of the centre of the label rectangle, the point the glyphs turn about; for a rotation in [90, 270) the transform continues with `translate(a b) scale(-1)`, `a` and `b` the sums of the text box's pixel columns and of its rows, the 180-degree turn about the text box's centre that keeps the glyphs upright (Q-MISC-110, resolution: (a)); each unexpanded cell is a `<rect>` with its definition name and instance id as `text` (Magic's large font, omitted when the box is smaller than `BBB`). Label text is escaped, and control characters, ill-formed UTF-8 (overlong forms, surrogates, code points past U+10FFFF, truncated sequences; one U+FFFD per byte) and the non-characters U+FFFE and U+FFFF are replaced by U+FFFD, so the document is always well formed. The document uses no scripting, no external references and no embedded fonts. A document that would have more than 2 000 000 elements, counting XML elements and the subpaths of each `path`, is not written (`DISPLAY-EXPORT-002`, a crafted-input limit in both `magic-compat` settings).
- **PNG.** 8-bit RGB (RGBA when a transparent background is asked), non-interlaced, chunks IHDR, IDAT (one zlib stream at level 6, window 15, memory level 8, default strategy, cut into IDAT chunks of at most 1 MiB) and IEND, filter type 0 on every row, at the view's pixel size or a requested size of at most 16 384 pixels per side (`DISPLAY-EXPORT-001`, in both `magic-compat` settings; nothing is written). Bitmap label text and cell names are not drawn in the PNG: the core has no bitmap-font rasteriser; label rectangles, port lines, font-label glyphs and cell boxes are.

A size that is not positive, or an SVG side over 16 384 pixels (which bounds the pixel runs of one line), is `DISPLAY-EXPORT-001`, nothing written, in both `magic-compat` settings (Q-MISC-112). SVG output SHALL be byte-identical for the same inputs on Linux x86_64, Linux aarch64 and macOS arm64: coordinates, font sizes and label rotations are integers, and a rotated font label's text is placed from its unrotated text box and the integer angle (the SVG reader turns it), so no floating-point or math-library result reaches the file. PNG output SHALL be byte-identical for the same inputs on the same platform. Across the three platforms it SHALL be byte-identical for scenes without rotated labels; the glyph outlines of a rotated label use the platform's sine and cosine (`display/font.cpp`), so their edge pixels may differ between platforms. The export's rasteriser uses integer arithmetic only, and the export and font sources are compiled without floating-point contraction. `plot svg` (capability `plot-output`) and the image export of `reliability-visualization` use this export.

Compatibility: native

(Hefesto decisions: docs/decisions/product.md#P-3, docs/decisions/audit/DECISIONS.md#D-37, docs/decisions/audit/DECISIONS.md#D-38) (See Q-MISC-52, Q-MISC-110, Q-MISC-111, Q-MISC-112, Q-MISC-121.)

#### Scenario: Rotated font label in the SVG export
- **GIVEN** a font label of font `FreeSans`, 8 pixels high, whose label rectangle's centre maps to pixel column 10 and row 12 from the top, its text box north-east of that point
- **WHEN** the view is exported as SVG with the label rotated by 45 degrees, and again rotated by 180 degrees
- **THEN** the first `text` has `font-family="FreeSans, Helvetica, Arial, sans-serif"` and `transform="rotate(-45 10 12)"`, the second `transform="rotate(-180 10 12) translate(a b) scale(-1)"` with `a` and `b` the sums of the text box's pixel columns and rows, the same bytes on every platform, in both `magic-compat` settings

#### Scenario: Rotated font label in the PNG export
- **GIVEN** a font label at point (10, 2) whose only glyph is the bar (1, 0)-(3, 8) of an 8-unit font, 8 units high, justified north-east of the point and rotated by 90 degrees, at one unit per pixel
- **WHEN** the view is exported as PNG
- **THEN** the bar, turned about the point, covers pixel columns 2 to 9 of rows 3 and 4, and none of the pixels of the unrotated bar

#### Scenario: Headless SVG export
- **GIVEN** a headless session showing a cell with metal1 and a label
- **WHEN** the view is exported as SVG at 512 × 484 pixels
- **THEN** the document's root has `width="512"`, `height="484"` and `viewBox="0 0 512 484"`, the metal1 geometry is filled with metal1's display colour and stipple, and the label's text is a `text` element

#### Scenario: PNG matches the view
- **GIVEN** a desktop layout window showing a cell
- **WHEN** the view is exported as PNG at the window's size
- **THEN** the image has the window's pixel size and each pixel inside the drawn layers has the colour of the topmost style drawn there

#### Scenario: Export size and element limits
- **WHEN** a PNG or SVG export is asked for 16 385 pixels on a side, or an SVG export would have more than 2 000 000 elements
- **THEN** the export fails with `DISPLAY-EXPORT-001` or `DISPLAY-EXPORT-002` and writes nothing, in both `magic-compat` settings

#### Scenario: Well-formed SVG from any label text
- **GIVEN** a label whose text contains `<`, `&`, a control character and an invalid UTF-8 byte
- **WHEN** the view is exported as SVG
- **THEN** the document parses as XML, with the markup characters escaped and the other two replaced by U+FFFD

#### Scenario: Byte-identical export
- **GIVEN** the same scene and export options
- **WHEN** the view is exported as SVG, and as PNG with no rotated label, on Linux x86_64, Linux aarch64 and macOS arm64
- **THEN** each format's bytes are the same on the three platforms and across runs

#### Scenario: Font label without glyph points
- **GIVEN** a font label whose text has no glyph outline points (only spaces)
- **WHEN** the view is exported as PNG
- **THEN** the export succeeds and draws no glyph pixels for it

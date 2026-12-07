# rect-csv-io

The importer and exporter sample of the Hefesto plugin SDK (`org.hefesto.samples.rect-csv-io`, prefix `example`, format `example.rect-csv`, extension `.csv`). Licence: Apache-2.0.

```
layer,x1,y1,x2,y2
polysilicon,0,0,10,10
metal1,20,0,30,10
```

```tcl
import -format example.rect-csv rects.csv            ;# paints each row into the edit cell, one undo group
export -format example.rect-csv -cell top out.csv    ;# the cell's own paint, layer by layer
```

**Format.** Each line is one rectangle, `layer,x1,y1,x2,y2`, in integer internal units, with x1 < x2 and y1 < y2. An optional header line `layer,x1,y1,x2,y2` (any case) may come before the first rectangle. Lines that start with `#` are comments. Blank lines are skipped, CRLF line ends are accepted, and spaces or tabs around a field are ignored. The exporter writes the header, then each layer's tiles in technology order and in the snapshot's canonical tile order. An export reads back to the same paint.

**Commands, not pointers.** The importer issues `box <x1>i <y1>i <x2>i <y2>i` and `paint <layer>` through `run_command`. The `i` suffix means internal units, whatever the `snap` setting. The host runs the import as one undo group and rolls it back on failure. The importer reads a host byte stream and never sees a path.

**Bounds and refusals.** An importer is a file reader, so every input is bounded. Each refusal is an error diagnostic that names the line:

| Code | Refusal |
|---|---|
| `EXAMPLE-CSV-001` | a line longer than 4 096 bytes (a CR before the LF does not count) |
| `EXAMPLE-CSV-002` | more than 500 000 rectangles (import, and export of a larger cell); each row costs the importer two of the host's 1 000 000 commands per callback |
| `EXAMPLE-CSV-003` | not exactly 5 fields |
| `EXAMPLE-CSV-004` | a coordinate that is not a decimal integer within ±1 000 000 000 |
| `EXAMPLE-CSV-005` | an empty rectangle (x1 ≥ x2 or y1 ≥ y2) |
| `EXAMPLE-CSV-006` | a layer name that is empty, longer than 64 bytes, or not made of `[A-Za-z0-9_.+-]` (no name can inject Tcl) |
| `EXAMPLE-CSV-007` | the host stream failed |

The reader (`src/rect_csv.hpp`) does not depend on the host. `tests/sdk/rect_csv_test.cpp` tests each refusal and each bound at its limit and one past it. `tests/fuzz/fuzz_plugin_rect_csv.cpp` fuzzes the importer in process. PLUGIN-IO-01 compares the imported cell with Magic painting the same three rectangles.
